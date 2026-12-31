"""RT64 keeps textures between laps, up to a limit."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for texture retention fixture")
class TextureRetentionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory(prefix="aero-texture-retention-")
        cls.addClassCleanup(temporary.cleanup)
        tree = Path(temporary.name)
        source = patched_file(RT64, "src/render/rt64_texture_cache.cpp", tree)
        production = method(source, "bool TextureMap::evict(")
        fixture = (ROOT / "tests/fixtures/rt64_texture_retention.cpp").read_text(encoding="utf-8")
        cpp = tree / "fixture.cpp"
        cpp.write_text(fixture.replace("@PRODUCTION@", production), encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        result = subprocess.run(["g++", "-std=c++17", str(cpp), "-o", str(cls.exe)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)

    def evict(self, commands):
        result = subprocess.run([str(self.exe)], input=commands, capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        return [tuple(map(int, line.split())) for line in result.stdout.splitlines()]

    def test_textures_survive_a_long_lap(self):
        self.assertEqual(self.evict("add 350 evict 5000"), [(350, 0, 0)])

    def test_oldest_textures_go_first_above_the_limit(self):
        self.assertEqual(self.evict("add 10 evict 50 add 1020 evict 100"), [(10, 0, 0), (1024, 1, 0)])

    def test_recent_textures_stay_above_the_limit(self):
        self.assertEqual(self.evict("add 2000 evict 4"), [(2000, 0, 0)])

    def test_replaced_textures_still_release_their_replacement(self):
        self.assertEqual(self.evict("add 5 replaced 3 evict 200"), [(5, 6, 3)])


if __name__ == "__main__":
    unittest.main()
