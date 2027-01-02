"""Run RT64's queue shutdown and every wait it has to end, without a ROM or GPU.

The fixture slows each waiter between checking its run flag and sleeping, so a
stop that notifies without taking the waiter's mutex is lost every time instead
of once in many runs.
"""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"
FIXTURES = ROOT / "tests/fixtures"
METHODS = (
    ("present", "void PresentQueue::stop("),
    ("present", "void PresentQueue::waitForPresentId("),
    ("present", "void PresentQueue::advanceToNextPresent("),
    ("workload", "void WorkloadQueue::stop("),
    ("workload", "void WorkloadQueue::waitForWorkloadId("),
    ("workload", "void WorkloadQueue::advanceToNextWorkload("),
)
SCENARIOS = ("present-id", "present-id-reached", "workload-id", "workload-id-reached",
             "present-frame", "configuration", "same-counters", "target",
             "present-cursor", "workload-cursor", "idle", "present-barrier", "workload-barrier")


def frame_waits(body):
    """Each interpolated-frame wait, from taking its lock through its shutdown return."""
    return re.findall(r"std::unique_lock<std::mutex> \w+\([^;]*interpolatedMutex\);.*?return;\s*\}", body, re.S)


def condition_wait(body, condition):
    """A worker loop's wait on one condition, with the lock it takes."""
    wait, = re.findall(
        rf"std::unique_lock<std::mutex> \w+\(\w+\);\s*{condition}\.wait\(.*?\n\s*\}}\);", body, re.S)
    return wait


def build(tree, name, source):
    cpp = tree / f"{name}.cpp"
    cpp.write_text(source, encoding="utf-8")
    exe = tree / f"{name}.exe"
    result = subprocess.run(
        ["g++", "-std=c++17", "-O1", "-pthread", "-I", str(FIXTURES), str(cpp), "-o", str(exe)],
        capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr)
    return exe


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++") and shutil.which("git"), "g++ and git needed for the shutdown fixtures")
class RT64ShutdownTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-rt64-shutdown-")
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.tree = Path(cls.temporary.name)
        cls.application = patched_file(RT64, "src/hle/rt64_application.cpp", cls.tree)
        sources = {
            "present": patched_file(RT64, "src/hle/rt64_present_queue.cpp", cls.tree),
            "workload": patched_file(RT64, "src/hle/rt64_workload_queue.cpp", cls.tree),
        }
        present, = frame_waits(method(sources["present"], "void PresentQueue::threadPresent("))
        configuration, = frame_waits(method(sources["workload"], "void WorkloadQueue::threadConfigurationUpdate("))
        same, target = frame_waits(method(sources["workload"], "void WorkloadQueue::renderThreadLoop("))
        source = (FIXTURES / "rt64_shutdown_waits.cpp").read_text(encoding="utf-8")
        for marker, text in (
            ("@PRESENT_FRAME_WAIT@", present), ("@CONFIGURATION_FRAME_WAIT@", configuration),
            ("@SAME_COUNTERS_WAIT@", same), ("@TARGET_WAIT@", target),
            ("@PRESENT_CURSOR_WAIT@", condition_wait(
                method(sources["present"], "void PresentQueue::threadLoop("), "cursorCondition")),
            ("@WORKLOAD_CURSOR_WAIT@", condition_wait(
                method(sources["workload"], "void WorkloadQueue::renderThreadLoop("), "cursorCondition")),
            ("@IDLE_WAIT@", condition_wait(
                method(sources["workload"], "void WorkloadQueue::idleThreadLoop("), "idleCondition")),
            ("@PRODUCTION_METHODS@", "\n".join(method(sources[name], signature) for name, signature in METHODS)),
        ):
            source = source.replace(marker, text.replace("InterpolatedFrameCounters", "FrameCounters"))
        cls.waits = build(cls.tree, "waits", source)

    def test_each_wait_ends_on_progress_and_on_shutdown(self):
        for scenario in SCENARIOS:
            with self.subTest(scenario=scenario):
                result = subprocess.run([str(self.waits), scenario], capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_application_stops_both_queues_before_joining_or_destroying_either(self):
        end = method(self.application, "void Application::end(")
        teardown = end[end.index("{") + 1:end.index("RenderHookDeinit")].replace("#   if SCRIPT_ENABLED", "#if 0")
        exe = build(self.tree, "application", r'''
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
static int stopped = 0, joined = 0, destroyed = 0, saved = 0;
struct Queue {
    void stop() { assert(joined == 0 && destroyed == 0); ++stopped; }
    void join() { assert(stopped == 2 && destroyed == 0); ++joined; }
    ~Queue() { assert(joined == 2); ++destroyed; }
};
struct { std::string path; } shaderCacheReport;
bool saveShaderCache() { assert(saved > 0 || (joined == 2 && destroyed == 0)); return ++saved; }
struct State { ~State() { assert(destroyed == 2); destroyed = 3; } };
int main() {
    auto workloadQueue = std::make_unique<Queue>(), presentQueue = std::make_unique<Queue>();
    auto state = std::make_unique<State>();
    {
''' + teardown + r'''
    }
    assert(stopped == 2 && joined == 2 && destroyed == 3 && saved == 1);
    {
''' + teardown + r'''
    }
}
''')
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
