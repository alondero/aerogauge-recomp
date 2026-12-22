"""The required-contract runner must not convert missing prerequisites into passes."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RUNNER = Path(__file__).resolve().parent / "run_required_unittests.py"
PASSING = "    def test_ok(self):\n        pass\n"


class RequiredUnittestRunnerTests(unittest.TestCase):
    def run_module(self, body, *extra):
        with tempfile.TemporaryDirectory(prefix="aero-required-") as temporary:
            (Path(temporary) / "contract_sample.py").write_text(
                "import unittest\n\nclass Sample(unittest.TestCase):\n" + body, encoding="utf-8")
            program = ("import runpy, sys; sys.path.insert(0, sys.argv[1]); "
                       "sys.argv = sys.argv[2:]; runpy.run_path(sys.argv[0], run_name='__main__')")
            return subprocess.run(
                [sys.executable, "-B", "-c", program, temporary, str(RUNNER), "contract_sample", *extra],
                capture_output=True, text=True, timeout=30)

    def test_passing_module_passes(self):
        result = self.run_module(PASSING)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_failing_test_fails(self):
        self.assertEqual(self.run_module("    def test_bad(self):\n        self.fail('broken')\n").returncode, 1)

    def test_skip_is_a_failure_even_beside_a_pass(self):
        result = self.run_module(
            PASSING + "    @unittest.skip('dependency missing')\n    def test_skipped(self):\n        pass\n")
        self.assertEqual(result.returncode, 1)
        self.assertIn("test_skipped (contract_sample.Sample.test_skipped): dependency missing", result.stderr)

    def test_skipped_class_is_a_failure(self):
        result = self.run_module(
            "    @classmethod\n    def setUpClass(cls):\n        raise unittest.SkipTest('no compiler')\n" + PASSING)
        self.assertEqual(result.returncode, 1)
        self.assertIn("no compiler", result.stderr)

    def test_empty_module_is_a_failure(self):
        result = self.run_module("    pass\n")
        self.assertEqual(result.returncode, 1)
        self.assertIn("no tests", result.stderr)

    def test_missing_module_is_a_failure(self):
        self.assertEqual(self.run_module(PASSING, "contract_absent").returncode, 1)

    def test_no_names_is_a_usage_error(self):
        result = subprocess.run([sys.executable, "-B", str(RUNNER)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)


if __name__ == "__main__":
    unittest.main()
