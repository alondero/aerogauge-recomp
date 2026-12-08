"""The required-contract runner must not convert missing prerequisites into passes."""
import io
import types
import unittest
from contextlib import redirect_stderr
from unittest.mock import patch

from tests import run_required_unittests as required


class RequiredUnittestRunnerTests(unittest.TestCase):
    def run_main(self, result):
        runner = unittest.mock.Mock()
        runner.run.return_value = result
        with patch.object(required.unittest.defaultTestLoader, "loadTestsFromNames", return_value="suite"), \
             patch.object(required.unittest, "TextTestRunner", return_value=runner):
            stderr = io.StringIO()
            with redirect_stderr(stderr):
                code = required.main(["contract.module"])
        return code, stderr.getvalue()

    def successful(self, skipped=()):
        result = types.SimpleNamespace(skipped=list(skipped), testsRun=1)
        result.wasSuccessful = lambda: True
        return result

    def test_success_without_skips_passes(self):
        code, _ = self.run_main(self.successful())
        self.assertEqual(code, 0)

    def test_skip_is_a_failure_even_when_unittest_succeeds(self):
        skipped = [("contract.test", "dependency missing")]
        code, stderr = self.run_main(self.successful(skipped))
        self.assertEqual(code, 1)
        self.assertIn("dependency missing", stderr)

    def test_empty_suite_is_a_failure(self):
        result = self.successful()
        result.testsRun = 0
        code, stderr = self.run_main(result)
        self.assertEqual(code, 1)
        self.assertIn("no tests", stderr)


if __name__ == "__main__":
    unittest.main()
