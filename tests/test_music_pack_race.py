"""Race headless with a generated music pack: it must play, switch on the final lap and shut down cleanly."""
import json
import math
import re
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RATE = 32000
SECONDS = 2
RACE_SONG = "RUSHING_WIND"
FINAL_LAP_SONG = "RUSHING_WIND_FINAL_LAP"


def write_tone(path, frequency):
    samples = [round(16000 * math.sin(2 * math.pi * frequency * i / RATE)) for i in range(RATE * SECONDS)]
    with wave.open(str(path), "wb") as file:
        file.setparams((1, 2, RATE, 0, "NONE", ""))
        file.writeframes(struct.pack(f"<{len(samples)}h", *samples))


def write_pack(directory):
    directory.mkdir()
    write_tone(directory / "race.wav", 440)
    write_tone(directory / "final.wav", 660)
    manifest = {"schema": 1, "id": "race-test", "name": "Race test",
                "tracks": {RACE_SONG: "race.wav", FINAL_LAP_SONG: "final.wav"}}
    (directory / "music_pack.json").write_text(json.dumps(manifest))


def write_drive(path):
    held = [(560, 0), (400, 0x8000)]
    records = [{"type": "header", "format": "aero-input-trace", "version": 1, "clock": "input-read", "ports": 1}]
    records += [{"type": "run", "frames": frames, "buttons": buttons, "stick_x": 0, "stick_y": 0}
                for frames, buttons in held]
    records.append({"type": "end", "frames": sum(frames for frames, _ in held)})
    path.write_text("".join(json.dumps(record, separators=(",", ":")) + "\n" for record in records))


def write_scenario(path, pack, drive):
    path.write_text(json.dumps({
        "schema": 1,
        "name": "music pack race",
        "warp": "1:1",
        "max_vis": 2100,
        "timeout_seconds": 120,
        "input": {"replay": str(drive), "exit_on_end": True},
        "developer_env": {"AERO_MUSIC_PACK": str(pack), "AERO_ACTION_SCRIPT": "1500:one_lap",
                          "AERO_AUDIO_RMS": "1"},
        "expect": {"max_state_at_least": 5, "min_swaps": 1, "replay_complete": True, "log_contains": [
            f"playing {RACE_SONG} from the music pack", f"playing {FINAL_LAP_SONG} from the music pack"]},
    }))


def main():
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        write_pack(work / "pack")
        write_drive(work / "drive.jsonl")
        write_scenario(work / "scenario.json", work / "pack", work / "drive.jsonl")
        run = subprocess.run([sys.executable, "-B", str(ROOT / "tools/run_game_scenario.py"), str(work / "scenario.json"),
                              "--exe", sys.argv[1], "--artifacts-dir", str(work / "artifacts")],
                             capture_output=True, text=True)
        logs = "".join(path.read_text(errors="replace") for path in (work / "artifacts").rglob("*.log"))
        if run.returncode != 0:
            sys.exit(f"the race failed\n{run.stdout}{run.stderr}{logs[-4000:]}")
        starts = [logs.index(f"playing {song} from") for song in (RACE_SONG, FINAL_LAP_SONG)]
        if starts != sorted(starts):
            sys.exit("the final lap song started before the race song")
        levels = [int(level) for level in re.findall(r"rms=\d+ music=(\d+)", logs)]
        if not levels or max(levels) < 1000:
            sys.exit(f"the music pack was not heard: {levels}")
    print("PASS music pack race")


if __name__ == "__main__":
    main()
