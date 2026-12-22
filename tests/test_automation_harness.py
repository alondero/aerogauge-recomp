"""Run main.cpp's replay, retrace-exit and result wiring under the real scenario runner.

The fixture compiles the production input callback, retrace callback and exit
paths with the real replay runtime and result writer. tools/run_game_scenario.py
then launches it as the game, so the C++ writer and the Python reader have to
agree on the result format. No ROM, SDL or GPU is needed.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from tests.patched_source import method

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import run_game_scenario

WIRING = (
    "static aero::harness::Snapshot harness_snapshot(",
    "static aero::harness::WarpReport harness_warp_report(",
    "static void print_boot_summary(",
    "static aero::harness::Outcome write_harness_result(",
    "[[noreturn]] static void boot_summary_and_exit(",
    "[[noreturn]] static void harness_summary_and_exit(",
    "static bool input_get_input(int controller_num",
    "static void vi_cb(",
)
TRACE = "\n".join(json.dumps(line) for line in (
    {"type": "header", "format": "aero-input-trace", "version": 1, "clock": "input-read", "ports": 1},
    {"type": "run", "frames": 2, "buttons": 0x8000, "stick_x": -30, "stick_y": 20},
    {"type": "run", "frames": 1, "buttons": 0x4000, "stick_x": 10, "stick_y": -20},
    {"type": "end", "frames": 3},
)) + "\n"
LIVE = "input p1=0008:1:-1 p2=0004"
REPLAYED = ["input p1=8000:-1:1 p2=0004"] * 2 + ["input p1=4000:1:-1 p2=0004"]


@unittest.skipUnless(shutil.which("g++"), "g++ needed for the automation fixture")
class AutomationWiringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-automation-")
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.root = Path(cls.temporary.name)
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        fixture = (ROOT / "tests/fixtures/automation_game.cpp").read_text(encoding="utf-8")
        cpp = cls.root / "automation_game.cpp"
        cpp.write_text(fixture.replace(
            "@PRODUCTION_WIRING@", "\n".join(method(main, name) for name in WIRING)), encoding="utf-8")
        cls.exe = cls.root / "automation_game.exe"
        sources = [ROOT / "src" / name for name in (
            "aero_replay.cpp", "aero_replay_runtime.cpp", "aero_harness_report.cpp")]
        built = subprocess.run(
            ["g++", "-std=c++20", "-O1", "-I", str(ROOT / "src"), str(cpp), *map(str, sources),
             "-o", str(cls.exe)], capture_output=True, text=True)
        if built.returncode:
            raise RuntimeError(built.stderr)
        (cls.root / "trace.jsonl").write_bytes(TRACE.encode("utf-8"))

    def run_scenario(self, **overrides):
        scenario = {"schema": 1, "name": self.id().rsplit(".", 1)[1], "warp": "2:3",
                    "max_vis": 10, "timeout_seconds": 20, **overrides}
        path = self.root / "scenario.json"
        path.write_text(json.dumps(scenario), encoding="utf-8")
        result = subprocess.run(
            [sys.executable, "-B", str(ROOT / "tools/run_game_scenario.py"), str(path),
             "--exe", str(self.exe), "--artifacts-dir", str(self.root / "artifacts")],
            cwd=ROOT, capture_output=True, text=True, timeout=40)
        artifact = max((self.root / "artifacts").iterdir(), key=lambda item: item.stat().st_mtime_ns)
        report = json.loads((artifact / "runner-result.json").read_text(encoding="utf-8"))
        log = (artifact / "stderr.log").read_text(encoding="utf-8").splitlines()
        return result, report, log

    def test_replay_overrides_live_input_on_port_one_and_its_end_exits_the_run(self):
        result, report, log = self.run_scenario(input={"replay": "trace.jsonl"})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual([line for line in log if line.startswith("input ")], REPLAYED)
        native = report["native_result"]
        self.assertEqual((native["reason"], native["vis"], native["swaps"]), ("replay_complete", 3, 3))
        self.assertEqual(native["replay"]["frames_consumed"], 3)
        self.assertIn("flushes eeprom=1 config=1", log)

    def test_run_continues_past_the_replay_until_the_retrace_limit(self):
        result, report, log = self.run_scenario(input={"replay": "trace.jsonl", "exit_on_end": False})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual((report["native_result"]["reason"], report["native_result"]["vis"]), ("max_vis", 10))
        self.assertEqual([line for line in log if line.startswith("input ")][3:], ["input p1=0000:0:0 p2=0004"] * 7)

    def test_live_input_reaches_the_game_without_a_replay(self):
        result, report, log = self.run_scenario()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual([line for line in log if line.startswith("input ")], [LIVE] * 10)
        self.assertEqual(report["native_result"]["reason"], "max_vis")
        self.assertIn("flushes eeprom=1 config=1", log)

    def test_writer_and_runner_agree_on_every_checked_field(self):
        result, report, _ = self.run_scenario(
            input={"replay": "trace.jsonl"}, expect={"max_state_at_least": 6, "min_swaps": 4})
        self.assertEqual(result.returncode, 1)
        self.assertEqual(report["failures"], ["max_state 5 < 6", "swaps 3 < 4"])

    def test_unreadable_replay_fails_with_a_result_the_runner_can_read(self):
        path = self.root / "bad.jsonl"
        path.write_text("not a trace\n", encoding="utf-8")
        result, report, log = self.run_scenario(input={"replay": "bad.jsonl"})
        self.assertEqual(result.returncode, 1)
        self.assertEqual(report["process_exit_code"], 2)
        self.assertEqual(report["native_result"]["reason"], "invalid_replay")
        self.assertFalse(any(line.startswith("input ") for line in log))


@unittest.skipUnless(shutil.which("g++"), "g++ needed for the result writer fixture")
class ResultEncodingTests(unittest.TestCase):
    def test_every_reason_byte_round_trips_through_the_runner(self):
        reason = "".join(map(chr, range(1, 128))) + "\u65e5\u672c"
        with tempfile.TemporaryDirectory(prefix="aero-result-") as temporary:
            root = Path(temporary)
            (root / "reason.txt").write_bytes(reason.encode("utf-8"))
            (root / "writer.cpp").write_text(r'''
#include <fstream>
#include <iterator>
#include "aero_harness_report.h"
int main(int, char** argv) {
    std::ifstream input(argv[1], std::ios::binary);
    const std::string reason((std::istreambuf_iterator<char>(input)), {});
    aero::harness::write_result({}, {}, {reason, 0});
}
''', encoding="utf-8")
            exe = root / "writer.exe"
            subprocess.run(
                ["g++", "-std=c++20", "-I", str(ROOT / "src"), str(root / "writer.cpp"),
                 *[str(ROOT / "src" / name) for name in (
                     "aero_replay.cpp", "aero_replay_runtime.cpp", "aero_harness_report.cpp")],
                 "-o", str(exe)], check=True)
            output = root / "result.json"
            subprocess.run([str(exe), str(root / "reason.txt")], check=True,
                           env={**os.environ, "AERO_HARNESS_RESULT": str(output)})
            self.assertEqual(run_game_scenario.load_native_result(output)["reason"], reason)


class CheckedInScenarioTests(unittest.TestCase):
    def test_checked_in_scenarios_load_with_their_recordings(self):
        scenarios = sorted((ROOT / "scenarios").glob("*.json"))
        self.assertTrue(scenarios)
        for path in scenarios:
            with self.subTest(scenario=path.name):
                replay = run_game_scenario.load_scenario(path)["input"].get("replay")
                if replay is not None:
                    lines = Path(replay).read_text(encoding="utf-8").splitlines()
                    self.assertEqual(json.loads(lines[0])["format"], "aero-input-trace")
                    self.assertEqual(json.loads(lines[-1])["type"], "end")


if __name__ == "__main__":
    unittest.main()
