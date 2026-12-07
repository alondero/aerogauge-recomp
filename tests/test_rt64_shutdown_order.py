"""Pin RT64's two-phase queue shutdown ordering without a ROM or GPU."""
import shutil
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("git"), "git needed to replay the dependency series")
class RT64ShutdownOrderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-rt64-shutdown-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        cls.application = patched_file(RT64, "src/hle/rt64_application.cpp", tree)
        cls.present_cpp = patched_file(RT64, "src/hle/rt64_present_queue.cpp", tree)
        cls.workload_cpp = patched_file(RT64, "src/hle/rt64_workload_queue.cpp", tree)
        cls.present_h = patched_file(RT64, "src/hle/rt64_present_queue.h", tree)
        cls.workload_h = patched_file(RT64, "src/hle/rt64_workload_queue.h", tree)

    def test_application_signals_both_queues_before_joining_or_destroying_either(self):
        end = method(self.application, "void Application::end(")
        workload_stop = end.index("workloadQueue->stop()")
        present_stop = end.index("presentQueue->stop()")
        workload_join = end.index("workloadQueue->join()")
        present_join = end.index("presentQueue->join()")
        present_reset = end.index("presentQueue.reset()")
        workload_reset = end.index("workloadQueue.reset()")
        state_reset = end.index("state.reset()")

        self.assertLess(max(workload_stop, present_stop), min(workload_join, present_join))
        self.assertLess(max(workload_join, present_join), min(present_reset, workload_reset))
        self.assertLess(max(present_reset, workload_reset), state_reset)

    def test_queues_expose_separate_stop_and_join_phases(self):
        self.assertIn("void stop();", self.present_h)
        self.assertIn("void join();", self.present_h)
        self.assertIn("void stop();", self.workload_h)
        self.assertIn("void join();", self.workload_h)
        self.assertIn("presentIdCondition.notify_all();", method(self.present_cpp, "void PresentQueue::stop("))
        self.assertIn("workloadIdCondition.notify_all();", method(self.workload_cpp, "void WorkloadQueue::stop("))

    def test_cross_queue_waits_remain_shutdown_aware(self):
        self.assertIn("!threadsRunning", method(self.workload_cpp, "void WorkloadQueue::waitForWorkloadId("))
        self.assertIn("!presentThreadRunning", method(self.present_cpp, "void PresentQueue::waitForPresentId("))


if __name__ == "__main__":
    unittest.main()
