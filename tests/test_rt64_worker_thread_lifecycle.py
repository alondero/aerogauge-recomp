"""Pin RT64's worker-thread start and stop handshakes without a ROM or GPU.

A worker that publishes its own run flag after starting can overwrite the
creator's stop, and a stop stored without the condition mutex can land
between the worker's predicate check and its wait. Before patch 0064 the
specialized-shader compilers set threadRunning inside loop() while the
constructor cleared it, so a compiler that started quickly compiled one
shader and exited; with one compiler, as on two logical CPUs, the game stayed
on ubershaders. Unlocked stops then left a compiler waiting at shutdown and
Application::end() never returned (issue #82).
"""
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
class RT64WorkerThreadLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-rt64-workers-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        cls.shaders = patched_file(RT64, "src/render/rt64_raster_shader_cache.cpp", tree)
        cls.textures = patched_file(RT64, "src/render/rt64_texture_cache.cpp", tree)

    def test_creator_publishes_the_run_flag_before_starting_each_worker(self):
        compiler = compact(method(self.shaders, "RasterShaderCache::CompilationThread::CompilationThread("))
        self.assertRegex(compiler, r"threadRunning = true;.*std::thread>\(&CompilationThread::loop")
        self.assertNotIn("threadRunning = false;", compiler)

        cache = compact(method(self.textures, "TextureCache::TextureCache("))
        self.assertRegex(cache, r"uploadThreadRunning = true;.*std::thread>\(&TextureCache::uploadThreadLoop")

    def test_workers_never_publish_their_own_run_flag(self):
        self.assertNotIn("threadRunning = ", method(self.shaders, "void RasterShaderCache::CompilationThread::loop("))
        self.assertNotIn("uploadThreadRunning = ", method(self.textures, "void TextureCache::uploadThreadLoop("))

    def test_stop_clears_the_run_flag_under_the_wait_mutex_before_notifying(self):
        compiler = compact(method(self.shaders, "RasterShaderCache::CompilationThread::~CompilationThread("))
        self.assertRegex(compiler, r"lock\(shaderCache->descQueueMutex\); threadRunning = false; \}"
                                   r".*descQueueChanged\.notify_all\(\);.*join\(\)")

        stream = compact(method(self.textures, "TextureCache::StreamThread::~StreamThread("))
        self.assertRegex(stream, r"lock\(textureCache->streamDescStackMutex\); threadRunning = false; \}"
                                 r".*streamDescStackChanged\.notify_all\(\);.*join\(\)")

        cache = compact(method(self.textures, "TextureCache::~TextureCache("))
        self.assertRegex(cache, r"lock\(uploadQueueMutex\); uploadThreadRunning = false; \}"
                                r".*uploadQueueChanged\.notify_all\(\);.*uploadThread->join\(\)")


if __name__ == "__main__":
    unittest.main()
