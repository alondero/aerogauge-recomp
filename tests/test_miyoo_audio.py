"""Compare the Miyoo audio mixer with output recorded from the game's own audio microcode.

The expected hashes come from the RSPRecomp translation of aspMain run on the same
synthetic noise and commands. Each case mixes one voice through rising, falling,
steady, saturated or resumed volume ramps. No ROM data is stored here.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("clang")
MICROCODE = """
9259809eb8154f46
ccaeb89770842074
7e147e6acb8eb2e0
c649537136b5096c
441adfbb8c4cafdf
8986346f9e649f77
7b4229023025b7ab
"""


class MiyooAudioTests(unittest.TestCase):
    @unittest.skipUnless(CC and sys.platform == "linux", "Linux and a host C compiler are required")
    def test_volume_ramps_and_mixing_match_the_microcode(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "miyoo-audio"
            build = subprocess.run([CC, "-std=gnu11", "-O2", "-fno-strict-aliasing",
                                    str(ROOT / "tests/test_miyoo_audio.c"), "-o", str(executable)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual(run.stdout.split(), MICROCODE.split())


if __name__ == "__main__":
    unittest.main()
