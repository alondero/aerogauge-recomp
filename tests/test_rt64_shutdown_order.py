"""Pin RT64's two-phase queue shutdown ordering without a ROM or GPU."""
import shutil
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"


def compact(source):
    return " ".join(source.split())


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

    def test_stop_locks_each_condition_mutex_before_notifying(self):
        present_stop = compact(method(self.present_cpp, "void PresentQueue::stop("))
        workload_stop = compact(method(self.workload_cpp, "void WorkloadQueue::stop("))

        self.assertRegex(present_stop, r"scoped_lock\s+\w+\(presentIdMutex\);.*presentIdCondition\.notify_all\(\);")
        self.assertRegex(workload_stop, r"scoped_lock\s+\w+\(idleMutex\);.*idleCondition\.notify_all\(\);")
        self.assertRegex(workload_stop, r"scoped_lock\s+\w+\(workloadIdMutex\);.*workloadIdCondition\.notify_all\(\);")

    def test_stop_wakes_interpolated_frame_waiters_under_the_shared_mutex(self):
        present_stop = compact(method(self.present_cpp, "void PresentQueue::stop("))
        workload_stop = compact(method(self.workload_cpp, "void WorkloadQueue::stop("))
        shared_lock = r"scoped_lock\s+\w+\(ext\.sharedResources->interpolatedMutex\);.*interpolatedCondition\.notify_all\(\);"

        self.assertRegex(present_stop, shared_lock)
        self.assertRegex(workload_stop, shared_lock)

    def test_interpolated_frame_waits_wake_for_shutdown_before_mutating_state(self):
        present = compact(method(self.present_cpp, "void PresentQueue::threadPresent("))
        update = compact(method(self.workload_cpp, "void WorkloadQueue::threadConfigurationUpdate("))
        render = compact(method(self.workload_cpp, "void WorkloadQueue::renderThreadLoop("))

        self.assertIn("return (frameCounters.available > targetIndex) || ((frameCounters.available == targetIndex) && frameCounters.skipped) || !presentThreadRunning;", present)
        self.assertIn("if (!presentThreadRunning) { return; }", present)
        self.assertIn("return (curFrameCounters.presented >= curFrameCounters.available) || !threadsRunning;", update)
        self.assertIn("if (!threadsRunning) { return; }", update)
        self.assertIn("return (prevFrameCounters.presented == 0) || (prevFrameCounters.presented >= prevFrameCounters.available) || !threadsRunning;", render)
        self.assertIn("return (prevFrameCounters.presented > targetIndex) || !threadsRunning;", render)
        self.assertGreaterEqual(render.count("if (!threadsRunning) { return; }"), 3)


if __name__ == "__main__":
    unittest.main()
