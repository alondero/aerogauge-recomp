"""Run thread_local destructors while a MinGW thread's storage is still live.

With GCC's emulated TLS on MinGW-w64 winpthreads, a std::thread's TLS block
is freed when the thread routine returns, before the C runtime runs that
thread's thread_local destructors (GCC bug 80816). Every renderer, runtime
and port thread joined during shutdown then destroys objects in freed memory,
and the window-close shutdown aborted with heap corruption (issue #82).
src/aero_thread_exit.c, linked with -Wl,--wrap=__cxa_thread_atexit, runs the
destructors from a pthread key that winpthreads releases before the TLS key.
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build_and_run(sources, extra=()):
    with tempfile.TemporaryDirectory(prefix="aero-tls-exit-") as temporary:
        exe = Path(temporary) / "fixture.exe"
        build = subprocess.run(["g++", "-std=c++17", "-O1", "-pthread", *map(str, sources),
                                *extra, "-o", str(exe)], capture_output=True, text=True)
        if build.returncode != 0:
            raise AssertionError(build.stderr)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=10).stdout.strip()


@unittest.skipUnless(sys.platform == "win32", "the hazard is specific to MinGW-w64")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for the TLS exit-order fixtures")
class ThreadExitOrderTests(unittest.TestCase):
    def test_shim_runs_destructors_while_thread_storage_is_live(self):
        result = build_and_run([ROOT / "tests/fixtures/thread_local_exit_shim.cpp",
                                "-x", "c", ROOT / "src/aero_thread_exit.c", "-x", "none"],
                               ["-Wl,--wrap=__cxa_thread_atexit"])
        self.assertEqual(result, "std::thread=live nested=live native=live")

    def test_toolchain_still_releases_tls_before_thread_local_destructors(self):
        """Canary: if this fails, the toolchain is fixed and the shim can go."""
        result = build_and_run([ROOT / "tests/fixtures/thread_local_exit_order.cpp"])
        self.assertEqual(result, "released")


if __name__ == "__main__":
    unittest.main()
