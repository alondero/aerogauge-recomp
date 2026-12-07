"""Source contract for the runtime's bounded main/graphics waits."""
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RUNTIME = ROOT / "lib/N64ModernRuntime"


@unittest.skipUnless((RUNTIME / ".git").exists(), "N64ModernRuntime submodule not initialized")
class RuntimeIdleWaitContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-runtime-waits-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        cls.recomp = patched_file(RUNTIME, "librecomp/src/recomp.cpp", tree)
        cls.events = patched_file(RUNTIME, "ultramodern/src/events.cpp", tree)

    def test_main_loop_uses_event_or_bounded_input_deadline(self):
        start = method(self.recomp, "void recomp::start(")
        self.assertNotIn("sleep_milliseconds(1)", start)
        self.assertIn("main_thread::wait_for_event_or", start)
        self.assertIn("cfg.main_thread_input_deadline", start)
        self.assertIn("while (next_input_deadline <= now)", start)

    def test_start_and_shutdown_wake_the_main_loop(self):
        start_game = method(self.recomp, "void recomp::start_game(")
        quit_runtime = method(self.recomp, "void ultramodern::quit(")
        self.assertIn("main_thread::wake", start_game)
        self.assertIn("main_thread::wake", quit_runtime)

    def test_graphics_queue_waits_for_actions_instead_of_polling(self):
        gfx_loop = method(self.events, "void gfx_thread_func(")
        self.assertNotIn("wait_dequeue_timed(action, 1ms)", gfx_loop)
        self.assertIn("wait_dequeue(action)", gfx_loop)
        self.assertIn("StopGraphicsAction", gfx_loop)

    def test_shutdown_posts_a_graphics_stop_before_joining(self):
        join = method(self.events, "void ultramodern::join_event_threads(")
        self.assertLess(join.index("StopGraphicsAction"), join.index("gfx_thread.join"))



if __name__ == "__main__":
    unittest.main()
