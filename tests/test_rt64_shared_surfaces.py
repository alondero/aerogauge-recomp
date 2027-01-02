"""RT64 keeps one multisampled surface per size instead of one per framebuffer."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"
METHODS = ("bool RenderTargetManager::attachSurface(", "void RenderTargetManager::takeSurface(",
           "void RenderTargetManager::resolveSurfaces(",
           "std::vector<RenderTarget *> RenderTargetManager::releaseIdleSurfaces(")


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for shared surface fixture")
class SharedSurfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory(prefix="aero-shared-surfaces-")
        cls.addClassCleanup(temporary.cleanup)
        tree = Path(temporary.name)
        header = patched_file(RT64, "src/render/rt64_render_target_manager.h", tree)
        source = patched_file(RT64, "src/render/rt64_render_target_manager.cpp", tree)
        fixture = (ROOT / "tests/fixtures/rt64_shared_surfaces.cpp").read_text(encoding="utf-8")
        cpp = tree / "fixture.cpp"
        cpp.write_text(fixture.replace("@SURFACE@", method(header, "struct MultisampledSurface {") + ";")
                       .replace("@PRODUCTION@", "\n".join(method(source, name) for name in METHODS)),
                       encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        result = subprocess.run(["g++", "-std=c++17", str(cpp), "-o", str(cls.exe)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)

    def scenario(self, name):
        result = subprocess.run([str(self.exe), name], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_the_display_ring_shares_one_surface(self):
        self.scenario("ring")

    def test_each_framebuffer_keeps_its_picture(self):
        self.scenario("contents")

    def test_a_new_framebuffer_starts_cleared(self):
        self.scenario("fresh")

    def test_an_unused_surface_is_released_without_losing_its_picture(self):
        self.scenario("stale")

    def test_presenting_does_not_need_the_surface(self):
        self.scenario("present")


if __name__ == "__main__":
    unittest.main()
