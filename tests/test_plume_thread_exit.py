"""Keep thread_local objects with destructors off threads that exit mid-session.

RT64 creates its ubershader pipelines on short-lived threads that exit during
renderer setup. With GCC's emulated TLS on MinGW-w64 winpthreads, a thread's
TLS block is freed before its thread_local destructors run (GCC bug 80816), so
each such destructor frees memory through a dangling object. With several
ubershader threads exiting while the graphics thread allocates, Vulkan startup
aborted with heap corruption (issue #82).
"""
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import PLUME, method, patched_plume_vulkan

ROOT = Path(__file__).resolve().parents[1]

# Plume code that runs on RasterShaderUber's pipeline threads.
PIPELINE_THREAD_CODE = (
    "VulkanGraphicsPipeline::VulkanGraphicsPipeline(",
    "VkRenderPass VulkanGraphicsPipeline::createRenderPass(",
)


@unittest.skipUnless((PLUME / ".git").exists(), "Plume submodule not initialized")
class PipelineThreadExitTests(unittest.TestCase):
    def test_pipeline_creation_has_no_thread_local_objects(self):
        with tempfile.TemporaryDirectory(prefix="aero-plume-tls-") as temporary:
            source = patched_plume_vulkan(Path(temporary))
        for signature in PIPELINE_THREAD_CODE:
            body = method(source, signature)
            found = re.findall(r"^\s*(?:static\s+)?thread_local[^;]*;", body, re.MULTILINE)
            self.assertFalse(found, f"{signature} keeps thread_local objects: {found}")


@unittest.skipUnless(sys.platform == "win32", "the hazard is specific to MinGW-w64")
@unittest.skipUnless(shutil.which("g++"), "g++ needed for the TLS exit-order fixture")
class MinGWThreadLocalExitOrderTests(unittest.TestCase):
    def test_toolchain_still_releases_tls_before_thread_local_destructors(self):
        """Canary: if this fails, the toolchain is fixed and patch 0064 can go."""
        with tempfile.TemporaryDirectory(prefix="aero-tls-order-") as temporary:
            exe = Path(temporary) / "fixture.exe"
            build = subprocess.run(["g++", "-std=c++17", "-O1", "-pthread",
                                    str(ROOT / "tests/fixtures/thread_local_exit_order.cpp"),
                                    "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.stdout.strip(), "released")


if __name__ == "__main__":
    unittest.main()
