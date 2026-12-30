"""One early or late game frame does not stop RT64 from generating frames in between."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for frame rate fixture")
class FrameRateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory(prefix="aero-frame-rate-")
        cls.addClassCleanup(temporary.cleanup)
        tree = Path(temporary.name)
        source = patched_file(RT64, "src/hle/rt64_vi.cpp", tree)
        production = "\n".join(method(source, signature) for signature in (
            "void VIHistory::pushFactor(", "uint32_t VIHistory::logicalRateFromFactors("))
        fixture = (ROOT / "tests/fixtures/rt64_frame_rate.cpp").read_text(encoding="utf-8")
        cpp = tree / "fixture.cpp"
        cpp.write_text(fixture.replace("@PRODUCTION@", production), encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        result = subprocess.run(["g++", "-std=c++17", str(cpp), "-o", str(cls.exe)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)

    def rates(self, *factors):
        result = subprocess.run([str(self.exe)], input=" ".join(map(str, factors)), capture_output=True, text=True,
                                timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        return [int(rate) for rate in result.stdout.split()]

    def test_rate_is_unknown_until_the_history_fills(self):
        self.assertEqual(self.rates(2, 2, 2), [0, 0, 30])

    def test_one_late_frame_keeps_the_rate(self):
        self.assertEqual(self.rates(2, 2, 2, 3, 2, 2, 2)[2:], [30] * 5)

    def test_late_frame_and_its_early_successor_keep_the_rate(self):
        self.assertEqual(self.rates(2, 2, 2, 3, 1, 2, 2)[2:], [30] * 5)

    def test_long_load_keeps_the_rate(self):
        self.assertEqual(self.rates(2, 2, 2, 40, 2, 2)[2:], [30] * 4)

    def test_lasting_change_is_followed(self):
        self.assertEqual(self.rates(2, 2, 2, 3, 3, 3)[2:], [30, 30, 20, 20])


if __name__ == "__main__":
    unittest.main()
