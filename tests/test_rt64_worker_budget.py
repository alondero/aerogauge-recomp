"""Run RT64's actual worker-count selection without a ROM or GPU."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import method, patched_file

ROOT = Path(__file__).resolve().parents[1]
RT64 = ROOT / "lib/rt64"


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for worker budget fixture")
class WorkerBudgetTests(unittest.TestCase):
    def test_configured_counts_override_automatic_counts(self):
        with tempfile.TemporaryDirectory(prefix="aero-worker-budget-") as temporary:
            tree = Path(temporary)
            header = patched_file(RT64, "src/hle/rt64_application.h", tree)
            source = patched_file(RT64, "src/hle/rt64_application.cpp", tree)
            types = "\n".join(method(header, signature) + ";" for signature in (
                "struct ApplicationWorkerCounts {", "struct ApplicationConfiguration {"))
            resolver = method(source, "ApplicationWorkerCounts resolveApplicationWorkerCounts(")
            fixture = (ROOT / "tests/fixtures/rt64_worker_budget.cpp").read_text(encoding="utf-8")
            fixture = fixture.replace("@PRODUCTION_TYPES@", types)
            fixture = fixture.replace("@PRODUCTION_RESOLVER@", resolver)
            setup = method(source, "Application::SetupResult Application::setup(")
            first = setup.index("const ApplicationWorkerCounts")
            last = setup.index(";", setup.index("std::make_unique<TextureCache>("))
            fixture = fixture.replace("@PRODUCTION_SETUP@", setup[first:last + 1])
            cpp = tree / "fixture.cpp"
            cpp.write_text(fixture, encoding="utf-8")
            exe = tree / "fixture.exe"
            build = subprocess.run(["g++", "-std=c++17", "-O1", str(cpp), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
