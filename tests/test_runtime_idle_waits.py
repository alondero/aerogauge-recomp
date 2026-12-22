"""Run the runtime's main loop and graphics thread through idle, wake and shutdown.

The fixture compiles the production loops against the real main-thread wait and
a queue that counts wake-ups without work, so a return to polling, a lost wake
or a shutdown that leaves the graphics thread asleep fails here.
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RUNTIME = ROOT / "lib/N64ModernRuntime"
MAIN_THREAD_HEADER = "ultramodern/include/ultramodern/main_thread.hpp"


@unittest.skipUnless((RUNTIME / ".git").exists(), "N64ModernRuntime submodule not initialized")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for the idle-wait fixture")
class RuntimeIdleWaitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-runtime-waits-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        recomp = patched_file(RUNTIME, "librecomp/src/recomp.cpp", tree)
        events = patched_file(RUNTIME, "ultramodern/src/events.cpp", tree)
        patched_file(RUNTIME, MAIN_THREAD_HEADER, tree)
        patched_file(RUNTIME, "ultramodern/src/main_thread.cpp", tree)
        start = method(recomp, "void recomp::start(")
        loop = start[start.index("auto next_input_deadline"):start.index("graphics_shutdown_ready.signal();")]
        source = (ROOT / "tests/fixtures/runtime_idle_waits.cpp").read_text(encoding="utf-8")
        for marker, text in (
            ("@PRODUCTION_EVENTS@", "\n".join(method(events, name) for name in (
                "void gfx_thread_func(", "void ultramodern::join_event_threads("))),
            ("@PRODUCTION_WAKES@", "\n".join(method(recomp, name) for name in (
                "void recomp::start_game(", "void ultramodern::quit("))),
            ("@PRODUCTION_MAIN_LOOP@", loop),
        ):
            source = source.replace(marker, text)
        cpp = tree / "fixture.cpp"
        cpp.write_text(source, encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        built = subprocess.run(
            ["g++", "-std=c++20", "-O1", "-pthread", "-I", str(tree / "ultramodern/include"), str(cpp),
             str(tree / "ultramodern/src/main_thread.cpp"), "-o", str(cls.exe)],
            capture_output=True, text=True)
        if built.returncode:
            raise RuntimeError(built.stderr)

    def run_scenario(self, scenario):
        result = subprocess.run([str(self.exe), scenario], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_main_loop_keeps_its_input_cadence_without_catching_up(self):
        self.run_scenario("cadence")

    def test_starting_and_quitting_wake_the_main_loop(self):
        self.run_scenario("wakes")

    def test_graphics_thread_sleeps_until_work_and_stops_after_the_main_loop(self):
        self.run_scenario("graphics")


if __name__ == "__main__":
    unittest.main()
