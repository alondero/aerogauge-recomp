"""Static contracts for the deterministic game automation harness."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AutomationHarnessIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.main = (ROOT / "src" / "main.cpp").read_text(encoding="utf-8")
        cls.cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")

    def test_game_binary_builds_replay_and_harness_modules(self):
        for source in ("src/aero_replay.cpp", "src/aero_replay_runtime.cpp", "src/aero_harness_report.cpp"):
            self.assertIn(source, self.cmake)

    def test_full_ctest_registers_automation_contracts(self):
        registration = self.cmake.index("add_test(NAME game_automation_contracts")
        body = self.cmake[registration:registration + 500]
        self.assertIn("tests.test_game_scenario", body)
        self.assertIn("tests.test_automation_harness", body)

    def test_input_callback_is_the_final_input_authority(self):
        callback = self.main.index("aero::replay_runtime::input_frame_callback")
        buttons = self.main.index("if (buttons) *buttons = b;", callback)
        self.assertLess(callback, buttons)

    def test_runtime_initializes_before_game_start(self):
        initialize = self.main.index("aero::replay_runtime::initialize_from_environment")
        start = self.main.index("recomp::start(cfg);")
        self.assertLess(initialize, start)

    def test_vi_retrace_owns_replay_completion_exit(self):
        vi = self.main.index("static void vi_cb()")
        end = self.main.index("RspExitReason aspMain", vi)
        body = self.main[vi:end]
        self.assertIn("aero::replay_runtime::should_exit()", body)
        self.assertIn("harness_summary_and_exit", body)

    def test_every_bounded_exit_publishes_a_result(self):
        self.assertIn("write_harness_result(", self.main)
        runtime_return = self.main.index("recomp::start(cfg);")
        tail = self.main[runtime_return:]
        self.assertIn("write_harness_result(\"runtime_return\"", tail)

    def test_checked_in_smoke_scenario_and_recording_exist(self):
        scenario = json.loads((ROOT / "scenarios" / "race-warp-smoke.json").read_text(encoding="utf-8"))
        recording = ROOT / "recordings" / "race-warp-smoke.jsonl"
        self.assertEqual(scenario["schema"], 1)
        self.assertEqual(scenario["input"]["replay"], "../recordings/race-warp-smoke.jsonl")
        self.assertTrue(recording.is_file())
        lines = recording.read_text(encoding="utf-8").splitlines()
        self.assertEqual(json.loads(lines[0])["format"], "aero-input-trace")
        self.assertEqual(json.loads(lines[-1])["type"], "end")


if __name__ == "__main__":
    unittest.main()
