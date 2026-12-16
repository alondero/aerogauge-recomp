import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import run_game_scenario


TRACE = """{\"type\":\"header\",\"format\":\"aero-input-trace\",\"version\":1,\"clock\":\"input-read\",\"ports\":1}
{\"type\":\"run\",\"frames\":4,\"buttons\":0,\"stick_x\":0,\"stick_y\":0}
{\"type\":\"end\",\"frames\":4}
"""


class ScenarioFixture(unittest.TestCase):
    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory(prefix="aero-scenario-test-")
        self.root = Path(self.tempdir.name)
        (self.root / "recording.jsonl").write_text(TRACE, encoding="utf-8")

    def tearDown(self):
        self.tempdir.cleanup()

    def write_scenario(self, data):
        path = self.root / "scenario.json"
        path.write_text(json.dumps(data), encoding="utf-8")
        return path

    def valid_scenario(self):
        return {
            "schema": 1,
            "name": "fake race",
            "warp": "2:3",
            "max_vis": 12,
            "timeout_seconds": 15,
            "input": {"replay": "recording.jsonl"},
            "expect": {
                "log_contains": ["fake boot"],
                "max_state_at_least": 5,
                "min_swaps": 2,
            },
        }


class ScenarioValidationTests(ScenarioFixture):
    def test_valid_scenario_resolves_replay(self):
        scenario = run_game_scenario.load_scenario(self.write_scenario(self.valid_scenario()))
        self.assertEqual(scenario["warp"], "2:3")
        self.assertEqual(scenario["input"]["replay"], (self.root / "recording.jsonl").resolve())

    def test_replay_fields_require_a_replay(self):
        data = self.valid_scenario()
        data["input"] = {"exit_on_end": True}
        with self.assertRaisesRegex(run_game_scenario.ScenarioError, "require scenario.input.replay"):
            run_game_scenario.load_scenario(self.write_scenario(data))

    def test_warp_range_is_validated(self):
        data = self.valid_scenario()
        data["warp"] = "7:1"
        with self.assertRaisesRegex(run_game_scenario.ScenarioError, "scenario.warp"):
            run_game_scenario.load_scenario(self.write_scenario(data))

    def test_unknown_top_level_expectation_is_rejected(self):
        data = self.valid_scenario()
        data["expect"]["driver_finished"] = True
        with self.assertRaisesRegex(run_game_scenario.ScenarioError, "unsupported scenario expectation"):
            run_game_scenario.load_scenario(self.write_scenario(data))


class ScenarioRunnerTests(ScenarioFixture):
    def write_fake_exe(self, result_overrides=None, exit_code=0):
        path = self.root / "fake_game.py"
        path.write_text(textwrap.dedent("""
            import json
            import os
            import sys
            from pathlib import Path

            result = {
                "schema": 1,
                "outcome": "passed",
                "reason": "replay_complete",
                "exit_code": 0,
                "vis": 12,
                "swaps": 3,
                "max_state": 5,
                "loaded_track": 2,
                "warp": {"requested": True, "applied": True, "failed": False, "track": 2, "craft": 3},
                "replay": {"configured": True, "recording": False, "active": True,
                           "complete": True, "failed": False, "total_frames": 4,
                           "frames_consumed": 4},
            }
            result.update(json.loads(os.environ["FAKE_RESULT_OVERRIDES"]))
            result["exit_code"] = int(os.environ.get("FAKE_EXIT_CODE", "0"))
            Path(os.environ["AERO_HARNESS_RESULT"]).write_text(json.dumps(result), encoding="utf-8")
            print("fake boot", file=sys.stderr)
            raise SystemExit(int(os.environ.get("FAKE_EXIT_CODE", "0")))
        """), encoding="utf-8")
        return path

    def run_runner(self, scenario_path, exe, extra_env=None):
        env = os.environ.copy()
        env["FAKE_RESULT_OVERRIDES"] = "{}"
        env["FAKE_EXIT_CODE"] = "0"
        if extra_env:
            env.update(extra_env)
        return subprocess.run(
            [sys.executable, str(ROOT / "tools" / "run_game_scenario.py"), str(scenario_path),
             "--exe", str(exe), "--artifacts-dir", str(self.root / "artifacts")],
            cwd=ROOT, env=env, capture_output=True, text=True, timeout=30)

    def test_fake_end_to_end_passes_and_preserves_evidence(self):
        scenario_path = self.write_scenario(self.valid_scenario())
        result = self.run_runner(scenario_path, self.write_fake_exe())
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("PASS fake race", result.stdout)
        artifact = Path(result.stdout.split("artifacts=", 1)[1].strip().rstrip(")"))
        runner_result = json.loads((artifact / "runner-result.json").read_text(encoding="utf-8"))
        self.assertEqual(runner_result["outcome"], "passed")
        environment = json.loads((artifact / "harness-environment.json").read_text(encoding="utf-8"))
        self.assertEqual(environment["AERO_WARP"], "2:3")
        self.assertEqual(environment["AERO_MODERN_MAX_VIS"], "12")
        self.assertTrue((artifact / "fixtures" / "input-replay.jsonl").is_file())
        self.assertIn("fake boot", (artifact / "stderr.log").read_text(encoding="utf-8"))

    def test_replay_incompletion_fails(self):
        scenario_path = self.write_scenario(self.valid_scenario())
        result = self.run_runner(
            scenario_path,
            self.write_fake_exe(),
            {"FAKE_RESULT_OVERRIDES": json.dumps({"replay": {
                "configured": True, "recording": False, "active": True,
                "complete": False, "failed": False, "total_frames": 4,
                "frames_consumed": 2}})},
        )
        self.assertEqual(result.returncode, 1)
        self.assertIn("replay_complete", result.stdout)

    def test_process_exit_must_match_native_exit(self):
        scenario_path = self.write_scenario(self.valid_scenario())
        result = self.run_runner(scenario_path, self.write_fake_exe(), {"FAKE_EXIT_CODE": "1"})
        self.assertEqual(result.returncode, 1)
        self.assertIn("process exited 1", result.stdout)


if __name__ == "__main__":
    unittest.main()
