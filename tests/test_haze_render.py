"""Draw Canyon Rush frames with the haze off and on: far scenery must move towards the haze, nearby scenery must stay clear."""
import json
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HAZE = (140, 130, 148)
WIDTH, HEIGHT = 320, 240
NEARBY_ROW = 210
CAPTURE_STRIDE = 100
CAPTURE_ANY_STATE = "-1"
RACE_CAPTURES = (501, 601)


def read_bmp(path):
    data = path.read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    width, height, _, bits = struct.unpack_from("<iiHH", data, 18)
    if (width, abs(height), bits) != (WIDTH, HEIGHT, 24):
        sys.exit(f"unexpected capture {width}x{height} at {bits} bits")
    stride = (width * 3 + 3) & ~3
    rows = [data[offset + y * stride:offset + y * stride + width * 3] for y in range(HEIGHT)]
    if height > 0:
        rows.reverse()
    return [[tuple(reversed(row[x * 3:x * 3 + 3])) for x in range(width)] for row in rows]


def render(executable, work, style):
    scenario = work / f"{style}.json"
    capture = work / f"{style}.bmp"
    scenario.write_text(json.dumps({
        "schema": 1, "name": f"haze {style}", "warp": "1:1", "max_vis": 1300, "timeout_seconds": 90,
        "developer_env": {"AERO_ATMOSPHERIC_HAZE": style, "AERO_DRAW_DISTANCE_SCALE": "100",
                          "AERO_DL_RENDER_OUT": str(capture), "AERO_DL_RENDER_STATE": CAPTURE_ANY_STATE,
                          "AERO_DL_RENDER_EVERY": str(CAPTURE_STRIDE)},
        "expect": {"max_state_at_least": 5, "min_swaps": 1},
    }))
    run = subprocess.run([sys.executable, "-B", str(ROOT / "tools/run_game_scenario.py"), str(scenario),
                          "--exe", executable, "--artifacts-dir", str(work / style)],
                         capture_output=True, text=True)
    if run.returncode != 0 or not capture.is_file():
        sys.exit(f"the {style} run made no capture\n{run.stdout}{run.stderr}")
    return capture


def distance(color):
    return sum(abs(channel - haze) for channel, haze in zip(color, HAZE))


def compare(clear, hazy):
    pairs = [(y, a, b) for y in range(HEIGHT) for a, b in zip(clear[y], hazy[y])]
    changed = [(a, b) for _, a, b in pairs if a != b]
    nearby = [1 - distance(b) / distance(a) for y, a, b in pairs if y >= NEARBY_ROW and distance(a) > 60]
    return len(changed), sum(distance(b) < distance(a) for a, b in changed), sum(nearby) / len(nearby)


def main():
    with tempfile.TemporaryDirectory() as temporary, ThreadPoolExecutor() as pool:
        work = Path(temporary)
        captures = list(pool.map(lambda style: render(sys.argv[1], work, style), ("Off", "Subtle")))
        frames = [compare(*(read_bmp(Path(f"{path}.{number}.bmp")) for path in captures)) for number in RACE_CAPTURES]
    for changed, towards, nearby in frames:
        print(f"changed={changed} towards_haze={towards} nearby_haze={nearby:.3f}")
        if changed < WIDTH * HEIGHT // 500:
            sys.exit("the haze did not reach the far scenery")
        if towards < changed * 0.95:
            sys.exit("far scenery moved away from the haze colour")
        if nearby > 0.1:
            sys.exit("the haze covers the track next to the car")


if __name__ == "__main__":
    main()
