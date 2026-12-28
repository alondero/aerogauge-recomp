"""The Miyoo renderer shows each finished picture once, at its retrace or before it is lost."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HH = ROOT / "miyoo/hh"
CC = shutil.which("gcc") or shutil.which("clang") or shutil.which("cc")
FLAGS = ["-std=gnu11", "-fsigned-char", "-w", "-D_LANGUAGE_C", "-DF3DEX_GBI", "-DPORT=1", "-DAERO=1",
         "-DHH_PORT_LAYER=1", "-DHH_XRAM=1", "-DPORT_RAWCC=1", "-D_GNU_SOURCE", "-DTARGET_HANDHELD=1",
         "-DTARGET_PC=1", "-DHH_NO_SDL=1", "-I", str(HH / "include"), "-I", str(HH / "include/ultra"),
         "-I", str(HH / "kit/platform"), "-I", str(HH), "-I", str(HH / "gfx"),
         "-include", str(HH / "include/hh_game.h")]
SOURCES = ("tests/test_miyoo_held_frame.c", "tests/test_miyoo_gfx_stubs.c", "miyoo/hh/gfx/gfx_cc.c")


class MiyooHeldFrameTests(unittest.TestCase):
    @unittest.skipUnless(CC and sys.platform == "linux", "a host C compiler on Linux is required")
    def test_each_way_a_waiting_picture_is_released(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "held-frame.exe"
            build = subprocess.run([CC, *FLAGS, *(str(ROOT / source) for source in SOURCES),
                                    "-o", str(executable), "-lm"], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
