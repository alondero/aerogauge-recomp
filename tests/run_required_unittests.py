#!/usr/bin/env python3
"""Run named unittest modules and treat skips or empty suites as failures."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def main(names=None) -> int:
    names = list(sys.argv[1:] if names is None else names)
    if not names:
        print("usage: run_required_unittests.py <unittest module> [...]", file=sys.stderr)
        return 2

    suite = unittest.defaultTestLoader.loadTestsFromNames(names)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    failed = not result.wasSuccessful()
    if result.testsRun == 0:
        print("ERROR: required contract run contained no tests", file=sys.stderr)
        failed = True
    if result.skipped:
        print("ERROR: required contract tests were skipped:", file=sys.stderr)
        for test, reason in result.skipped:
            print(f"  {test}: {reason}", file=sys.stderr)
        failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
