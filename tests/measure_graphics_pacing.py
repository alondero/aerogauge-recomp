"""Capture Windows display timing and guest progress in an isolated data directory.

Optional CPU affinity and RT64 worker counts support the low-core worker-budget
measurements in docs/performance.md (issue #82).
"""

import argparse
from collections import Counter
import csv
import ctypes
import json
import math
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import threading
import time
import uuid


LIVE_RACE = "scene=5 req=5 phase=3 race_mode=4"
SWAP = re.compile(r"fb swap #(\d+) -> VI_ORIGIN=0x[0-9a-f]+ \(vi=(\d+)\)")
WORKERS = re.compile(r"RT64 workers: logical=(\d+) raster=(\d+) ubershader=(\d+) texture=(\d+)")
BACKLOG = re.compile(r"workers count=\d+ shaders queued=(\d+) busy=(-?\d+) ready=(\d+)"
                     r" \| textures queued=(\d+) busy=(-?\d+)")
API_IDS = {"D3D12": 1, "Vulkan": 2}
CREATE_SUSPENDED = 0x00000004


def query_qpc(function):
    value = ctypes.c_longlong()
    getattr(ctypes.windll.kernel32, function)(ctypes.byref(value))
    return value.value


def distribution(values):
    if not values:
        return {"samples": 0, "p50_ms": None, "p95_ms": None, "p99_ms": None, "max_ms": None}
    values.sort()
    return {
        "samples": len(values),
        "p50_ms": round(statistics.median(values), 3),
        "p95_ms": round(values[math.ceil(len(values) * 0.95) - 1], 3),
        "p99_ms": round(values[math.ceil(len(values) * 0.99) - 1], 3),
        "max_ms": round(values[-1], 3),
    }


def summarize(rows, frequency, start, end):
    presents = []
    displayed = []
    dropped = 0
    tearing = 0
    modes = Counter()
    for row in rows:
        present = int(row["QPCTime"]) / frequency
        present_ms = float(row["msBetweenPresents"])
        if start <= present < end:
            dropped += row["Dropped"] == "1"
            tearing += row["AllowsTearing"] == "1"
            modes[row["PresentMode"]] += 1
            if present_ms > 0 and present - present_ms / 1000 >= start:
                presents.append(present_ms)
        if row["Dropped"] == "0":
            display = present + float(row["msUntilDisplayed"]) / 1000
            display_ms = float(row["msBetweenDisplayChange"])
            if start <= display < end and display_ms > 0 and display - display_ms / 1000 >= start:
                displayed.append(display_ms)
    return {
        "duration_s": round(end - start, 3),
        "present_intervals": distribution(presents),
        "display_intervals": distribution(displayed),
        "dropped_presents": dropped,
        "allows_tearing_presents": tearing,
        "present_modes": dict(modes),
    }


def process_cpu_seconds(handle):
    """Return user plus kernel time for a process handle, including after exit."""
    times = [ctypes.c_ulonglong() for _ in range(4)]
    if not ctypes.windll.kernel32.GetProcessTimes(int(handle), *map(ctypes.byref, times)):
        raise ctypes.WinError()
    return round((times[2].value + times[3].value) / 1e7, 3)


def start_game(command, root, env, stdout, affinity, before_resume=None):
    """Start the game suspended, prepare it, then let its first instruction run.

    RT64 sizes its pools from std::thread::hardware_concurrency(), which the
    MinGW runtime derives from the process affinity mask, so the mask must be
    in place before the renderer starts. before_resume(game) runs while the
    process is still suspended, so a tracer can attach to its PID first.
    """
    game = subprocess.Popen(command, cwd=root, env=env, stdout=stdout, stderr=subprocess.PIPE,
                            creationflags=CREATE_SUSPENDED)
    try:
        if before_resume:
            before_resume(game)
        if affinity and not ctypes.windll.kernel32.SetProcessAffinityMask(int(game._handle), affinity):
            raise ctypes.WinError()
    except BaseException:
        game.kill()
        game.wait()
        raise
    if ctypes.windll.ntdll.NtResumeProcess(int(game._handle)) != 0:
        game.kill()
        raise OSError("NtResumeProcess failed")
    return game


def wait_for_session(trace, seconds=2):
    """Give PresentMon's ETW session time to start; the game is still suspended.

    PresentMon buffers its console log when redirected, so its "Started
    recording" line cannot be awaited.
    """
    time.sleep(seconds)
    if trace.poll() is not None:
        raise ValueError("PresentMon stopped before launch. See presentmon.log.")


def capture(args, root, frequency):
    env = {key: value for key, value in os.environ.items() if not key.startswith("AERO_")}
    env.update(AERO_HEADLESS="0", AERO_HARNESS_LOG="1", AERO_INPUT_PULSE="1000:120:12:20:3",
               AERO_WARP=f"{args.track}:{args.craft}", AERO_MODERN_MAX_VIS=str(args.max_vis),
               AERO_AUDIO_STATS="1")
    if args.workers:
        env["AERO_RT64_WORKERS"] = args.workers
    if args.driver_cache:
        # NVIDIA's OpenGL/Vulkan driver honors this on Windows; an empty
        # directory gives a cold Vulkan pipeline cache without touching the
        # user's own. Direct3D 12 driver caches have no equivalent override.
        args.driver_cache.mkdir(parents=True, exist_ok=True)
        env["__GL_SHADER_DISK_CACHE_PATH"] = str(args.driver_cache)
    trace_seconds = math.ceil(args.max_vis / 60) + 17
    # The game is created suspended and PresentMon traces its PID in a unique
    # ETW session, so the trace covers the first present and no other instance.
    trace_log_path = root / "presentmon.log"
    session = f"AeroGauge-{uuid.uuid4().hex}"
    traces = []

    def attach_presentmon(game):
        cmd = [
            str(args.presentmon), "--process_id", str(game.pid), "--session_name",
            session, "--v1_metrics", "--qpc_time",
            "--no_console_stats", "--no_track_input",
            "--timed", str(trace_seconds), "--terminate_after_timed", "--terminate_on_proc_exit",
            "--output_file", str(root / "presents.csv"),
        ]
        traces.append(subprocess.Popen(cmd, stdout=trace_log, stderr=subprocess.STDOUT,
                                       creationflags=subprocess.CREATE_NO_WINDOW))
        wait_for_session(traces[0])

    with trace_log_path.open("wb") as trace_log, (
        root / "game.log"
    ).open("w", encoding="utf-8") as game_log, (root / "game-stdout.log").open("wb") as stdout:
        try:
            game = start_game([str(args.exe), "--data", str(root), str(args.rom)], root, env, stdout,
                              args.affinity, attach_presentmon)
            launched = query_qpc("QueryPerformanceCounter") / frequency
            trace = traces[0]
            try:
                # Bound the blocking log read if the game stalls before closing stderr.
                watchdog = threading.Timer(trace_seconds + 5, game.kill)
                watchdog.start()
                try:
                    records = []
                    for raw_line in game.stderr:
                        stamp = query_qpc("QueryPerformanceCounter") / frequency
                        line = raw_line.decode("utf-8", errors="replace").rstrip()
                        records.append((stamp, line))
                        game_log.write(f"{stamp:.6f} {line}\n")
                    if (code := game.wait()) != 0:
                        raise ValueError(f"Game did not exit normally (exit 0x{code & 0xFFFFFFFF:08X}). See game.log.")
                    cpu_seconds = process_cpu_seconds(game._handle)
                finally:
                    watchdog.cancel()
            finally:
                if game.poll() is None:
                    game.kill()
                    game.wait()
                game.stderr.close()
            if trace.wait(timeout=trace_seconds) != 0:
                raise ValueError("PresentMon capture failed. See presentmon.log.")
        finally:
            for trace in traces:
                if trace.poll() is None:
                    trace.kill()
                    trace.wait()
                    # ETW real-time sessions outlive a killed consumer. A leaked
                    # session keeps collecting, and later captures lose events.
                    subprocess.run(["logman", "stop", session, "-ets"], capture_output=True)
    return game.pid, records, launched, cpu_seconds


def first_stamp(records, text, launched):
    for stamp, line in records:
        if text in line:
            return round(stamp - launched, 3)
    return None


def worker_summary(records, launched, start, end):
    """Summarize configured pools, shader backlog and audio starvation."""
    workers = None
    for _, line in records:
        if match := WORKERS.search(line):
            workers = dict(zip(("logical", "raster", "ubershader", "texture"), map(int, match.groups())))
    samples = [(stamp, *map(int, match.groups())) for stamp, line in records
               if (match := BACKLOG.search(line))]
    queued = [sample for sample in samples if sample[1] > 0]
    # Samples are once per second, so a short queue can drain between them; the
    # last increase in compiled shaders bounds when specialisation caught up.
    grew = [now for previous, now in zip(samples, samples[1:]) if now[3] > previous[3]]
    starved = [stamp for stamp, line in records if "audio: playback starved" in line]
    return {
        "workers": workers,
        "shader_backlog": {
            "samples": len(samples),
            "max_queued": max((sample[1] for sample in samples), default=None),
            "last_queued_s": round(queued[-1][0] - launched, 3) if queued else None,
            "ready_at_end": samples[-1][3] if samples else None,
            "last_ready_increase_s": round(grew[-1][0] - launched, 3) if grew else None,
            "max_texture_queued": max((sample[4] for sample in samples), default=None),
        },
        "audio_rebuffers": {
            "total": len(starved),
            "warm_live_race": sum(start <= stamp <= end for stamp in starved),
        },
    }


def summarize_run(root, pid, records, frequency, launched, cpu_seconds):
    with (root / "presents.csv").open(newline="", encoding="utf-8-sig") as file:
        rows = [row for row in csv.DictReader(file) if int(row["ProcessID"]) == pid]
    if not rows:
        raise ValueError("No presents from the game PID. See presentmon.log.")
    runtime = Counter(row["Runtime"] for row in rows).most_common(1)[0][0]
    rows = [row for row in rows if row["Runtime"] == runtime]
    chains = Counter(row["SwapChainAddress"] for row in rows if row["Dropped"] == "0")
    if not chains:
        chains = Counter(row["SwapChainAddress"] for row in rows)
    chain = chains.most_common(1)[0][0]
    rows = sorted((row for row in rows if row["SwapChainAddress"] == chain),
                  key=lambda row: int(row["QPCTime"]))
    first = int(rows[0]["QPCTime"]) / frequency
    last = int(rows[-1]["QPCTime"]) / frequency

    swaps = []
    live_race = False
    for stamp, line in records:
        if "[state]" in line:
            live_race = LIVE_RACE in line
            if not live_race:
                swaps.clear()
        if live_race and (match := SWAP.search(line)):
            if first + 15 <= stamp <= last:
                swaps.append((stamp, *map(int, match.groups())))
    log = "\n".join(line for _, line in records)
    settings = json.loads((root / "graphics.json").read_text(encoding="utf-8"))
    api = API_IDS.get(settings.get("api_option"))
    initialised = f"RT64 renderer initialised (api={api})" if api else "RT64 renderer initialised"
    if (len(swaps) < 2 or "game-mode 0 race" not in log or "first send_dl" not in log
            or initialised not in log):
        raise ValueError("Capture did not contain a stable race on the selected API. See game.log.")
    start, start_swap, start_vi = swaps[0]
    end, end_swap, end_vi = swaps[-1]
    return {
        "process_id": pid,
        "runtime": runtime,
        "swapchain": chain,
        "process_cpu_s": cpu_seconds,
        "startup_s": {
            "renderer_initialised": first_stamp(records, "RT64 renderer initialised", launched),
            "first_present": round(first - launched, 3),
            "first_send_dl": first_stamp(records, "first send_dl", launched),
            "live_race": first_stamp(records, LIVE_RACE, launched),
        },
        **worker_summary(records, launched, start, end),
        "cold_first_10_s": summarize(rows, frequency, first, first + 10),
        "warm_live_race": {
            **summarize(rows, frequency, start, end),
            "guest_vi_range": [start_vi, end_vi],
            "guest_swap_range": [start_swap, end_swap],
            "guest_vi_per_s": round((end_vi - start_vi) / (end - start), 2),
            "guest_swaps_per_s": round((end_swap - start_swap) / (end - start), 2),
            "guest_swaps_per_vi": round((end_swap - start_swap) / (end_vi - start_vi), 4),
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("presentmon", "exe", "rom", "settings", "output"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--track", choices=range(1, 7), type=int, default=1)
    parser.add_argument("--craft", choices=range(1, 11), type=int, default=1)
    parser.add_argument("--max-vis", type=int, default=2580, metavar="VI",
                        help="guest VI limit, from 2580 to 5400 (default: 2580)")
    parser.add_argument("--affinity", type=lambda text: int(text, 16), default=0, metavar="HEX",
                        help="process affinity mask, e.g. 5 for logical CPUs 0 and 2")
    parser.add_argument("--workers", metavar="R,U,T",
                        help="AERO_RT64_WORKERS raster,ubershader,texture counts (0 = automatic)")
    parser.add_argument("--driver-cache", type=Path, metavar="DIR",
                        help="NVIDIA OpenGL/Vulkan shader cache directory (empty = cold)")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("This capture uses Windows PresentMon")
    if not 2580 <= args.max_vis <= 5400:
        parser.error("--max-vis must be from 2580 to 5400")
    root = args.output.resolve()
    try:
        for name in ("presentmon", "exe", "rom", "settings"):
            setattr(args, name, getattr(args, name).resolve(strict=True))
        root.mkdir(parents=True)
        shutil.copyfile(args.settings, root / "graphics.json")
        frequency = query_qpc("QueryPerformanceFrequency")
        pid, records, launched, cpu_seconds = capture(args, root, frequency)
        result = summarize_run(root, pid, records, frequency, launched, cpu_seconds)
        result.update(track=args.track, craft=args.craft, max_vis=args.max_vis,
                      affinity=f"{args.affinity:x}" if args.affinity else None,
                      requested_workers=args.workers,
                      driver_cache=str(args.driver_cache) if args.driver_cache else None)
        output = json.dumps(result, indent=2) + "\n"
        (root / "summary.json").write_text(output, encoding="utf-8")
        print(output, end="")
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"{error}\nCapture directory: {root}\n")


if __name__ == "__main__":
    main()
