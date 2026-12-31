"""Vulkan scissor offsets are never negative, so the widescreen HUD is drawn."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import PLUME, ROOT, method, patched_plume_vulkan


@unittest.skipUnless((PLUME / ".git").exists(), "Plume submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for Vulkan scissor fixture")
class ScissorBoundsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-scissor-bounds-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        source = patched_plume_vulkan(tree)
        fixture = (ROOT / "tests/fixtures/vulkan_scissor_bounds.cpp").read_text(encoding="utf-8")
        for signature in ("static VkRect2D toVkScissor(", "void VulkanCommandList::setScissors("):
            fixture += "\n" + method(source, signature) + "\n"
        cpp = tree / "fixture.cpp"
        cpp.write_text(fixture, encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        result = subprocess.run(["g++", "-std=c++17", str(cpp), "-o", str(cls.exe)],
                                capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)

    def scissors(self, *rects):
        result = subprocess.run([str(self.exe)], input=" ".join(rects), capture_output=True, text=True,
                                timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.strip()

    def test_shifted_widescreen_hud_keeps_its_right_edge(self):
        self.assertEqual(self.scissors("-2,0,1706,960"), "scissor 0,0,1706,960")

    def test_inside_rectangle_is_unchanged(self):
        self.assertEqual(self.scissors("10,20,30,50"), "scissor 10,20,20,30")

    def test_rectangle_outside_target_is_empty(self):
        self.assertEqual(self.scissors("-20,-30,-10,-5"), "scissor 0,0,0,0")

    def test_every_rectangle_is_bounded(self):
        self.assertEqual(self.scissors("-2,-3,10,10", "5,5,9,9"), "scissor 0,0,10,10 5,5,4,4")


if __name__ == "__main__":
    unittest.main()
