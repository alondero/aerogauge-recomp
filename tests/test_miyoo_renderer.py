"""Compile and run the Miyoo renderer's ROM-free pixel helpers."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("clang") or shutil.which("cc")


class MiyooRendererTests(unittest.TestCase):
    @unittest.skipUnless(CC, "a host C compiler is required")
    def test_video_gamma_and_clamped_tile_fold(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "miyoo-renderer.exe"
            build = subprocess.run([CC, "-std=c99", "-Wall", "-Wextra", "-Werror",
                                    str(ROOT / "tests/test_miyoo_renderer.c"),
                                    "-o", str(executable)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_switches_the_second_core_reads_are_set_before_it_draws(self):
        source = (ROOT / "miyoo/hh/gfx/gfx_soft.c").read_text(encoding="utf-8")
        rows, rest = source.split("static int batch_raster(", 1)
        startup = rest.split("static void raster_switches_init(void) {", 1)[1].split("\n}\n", 1)[0]
        set_in = lambda text: set(re.findall(r"\b(s\w+) = [^;=]*(?:getenv|\be\[0\])", text))
        game_thread_only = {"sBatchMin", "sCountAll", "sBoxState", "sSplitPx", "sTrilin", "sTd"}
        chosen_in_mip_lod_init = {"sMipLod", "sMipFar"}
        self.assertIn("sRowE", set_in(rows))
        self.assertIn("mip_lod_init();", startup)
        self.assertEqual(set_in(rows) - set_in(startup) - game_thread_only - chosen_in_mip_lod_init, set())


if __name__ == "__main__":
    unittest.main()
