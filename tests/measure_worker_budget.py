"""Run the issue #82 worker-budget matrix with tests/measure_graphics_pacing.py.

Each cell is a backend, a CPU affinity mask and an RT64 worker budget. Repeats
are interleaved across cells so drift from heat or background load is shared.
Every run keeps its own capture directory; results.json lists them all and
medians.json summarizes each cell.
"""

import argparse
import itertools
import json
from pathlib import Path
import statistics
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

METRICS = {
    "first_present_s": ("startup_s", "first_present"),
    "live_race_s": ("startup_s", "live_race"),
    "last_shader_ready_s": ("shader_backlog", "last_ready_increase_s"),
    "shaders_ready": ("shader_backlog", "ready_at_end"),
    "max_shaders_queued": ("shader_backlog", "max_queued"),
    "cold_display_p95_ms": ("cold_first_10_s", "display_intervals", "p95_ms"),
    "cold_dropped": ("cold_first_10_s", "dropped_presents"),
    "warm_present_p95_ms": ("warm_live_race", "present_intervals", "p95_ms"),
    "warm_present_p99_ms": ("warm_live_race", "present_intervals", "p99_ms"),
    "warm_display_p99_ms": ("warm_live_race", "display_intervals", "p99_ms"),
    "warm_display_max_ms": ("warm_live_race", "display_intervals", "max_ms"),
    "warm_dropped": ("warm_live_race", "dropped_presents"),
    "guest_vi_per_s": ("warm_live_race", "guest_vi_per_s"),
    "audio_rebuffers": ("audio_rebuffers", "total"),
    "process_cpu_s": ("process_cpu_s",),
}


def lookup(summary, path):
    for key in path:
        if summary is None:
            return None
        summary = summary.get(key)
    return summary


def median(values):
    values = [value for value in values if value is not None]
    return round(statistics.median(values), 3) if values else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--presentmon", type=Path, required=True)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--settings-dir", type=Path, required=True,
                        help="directory holding <API>.json graphics settings per backend")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--apis", nargs="+", default=["D3D12", "Vulkan"])
    parser.add_argument("--affinities", nargs="+", default=["5", "55"], metavar="HEX")
    parser.add_argument("--workers", nargs="+", default=["auto"], metavar="R,U,T|auto")
    parser.add_argument("--repeats", type=int, default=3)
    # Low-core runs reach the live race later; 3600 VIs keeps a warm window.
    parser.add_argument("--max-vis", type=int, default=3600)
    parser.add_argument("--cold", action="store_true",
                        help="give each run an empty NVIDIA OpenGL/Vulkan shader cache")
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(parents=True)

    cells = list(itertools.product(args.apis, args.affinities, args.workers))
    runs = []
    for repeat, (api, affinity, workers) in itertools.product(range(1, args.repeats + 1), cells):
        name = f"{api}-a{affinity}-w{workers.replace(',', '_')}-r{repeat}"
        command = [sys.executable, "-B", str(ROOT / "tests/measure_graphics_pacing.py"),
                   "--presentmon", str(args.presentmon), "--exe", str(args.exe), "--rom", str(args.rom),
                   "--settings", str(args.settings_dir / f"{api}.json"), "--output", str(root / name),
                   "--max-vis", str(args.max_vis), "--affinity", affinity]
        if workers != "auto":
            command += ["--workers", workers]
        if args.cold:
            command += ["--driver-cache", str(root / "driver-cache" / name)]
        print(f"run {name}", flush=True)
        result = subprocess.run(command, capture_output=True, text=True)
        summary = None
        if result.returncode == 0:
            summary = json.loads((root / name / "summary.json").read_text(encoding="utf-8"))
        else:
            print(result.stdout[-2000:] + result.stderr[-2000:], flush=True)
        runs.append({"name": name, "api": api, "affinity": affinity, "workers": workers,
                     "repeat": repeat, "ok": summary is not None,
                     **{metric: lookup(summary, path) for metric, path in METRICS.items()},
                     "pools": lookup(summary, ("workers",))})
        (root / "results.json").write_text(json.dumps(runs, indent=2) + "\n", encoding="utf-8")

    medians = []
    for api, affinity, workers in cells:
        cell = [run for run in runs if (run["api"], run["affinity"], run["workers"]) == (api, affinity, workers)]
        medians.append({"api": api, "affinity": affinity, "workers": workers,
                        "ok_runs": sum(run["ok"] for run in cell), "pools": cell[0]["pools"],
                        **{metric: median([run[metric] for run in cell]) for metric in METRICS}})
    output = json.dumps(medians, indent=2) + "\n"
    (root / "medians.json").write_text(output, encoding="utf-8")
    print(output, end="")
    return 0 if all(run["ok"] for run in runs) else 1


if __name__ == "__main__":
    sys.exit(main())
