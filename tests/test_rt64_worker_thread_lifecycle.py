"""Run RT64's worker-thread start and stop handshakes without a ROM or GPU.

A worker that publishes its own run flag after starting can overwrite the
creator's stop, and a stop stored without the condition mutex can land
between the worker's predicate check and its wait. Before patch 0064 the
specialized-shader compilers set threadRunning inside loop() while the
constructor cleared it, so a compiler that started quickly compiled one
shader and exited; with one compiler, as on two logical CPUs, the game stayed
on ubershaders. Unlocked stops then left a compiler waiting at shutdown and
Application::end() never returned (issue #82).

The fixture runs the production constructors, destructors and loops with run
flags that are slow to read and write, which makes both races happen every run.
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import ROOT, method, patched_file

RT64 = ROOT / "lib/rt64"
FIXTURES = ROOT / "tests/fixtures"
SHADER_METHODS = tuple("RasterShaderCache::CompilationThread::" + name for name in (
    "CompilationThread(", "~CompilationThread(")) + ("void RasterShaderCache::CompilationThread::loop(",)
TEXTURE_METHODS = (
    "TextureCache::StreamThread::StreamThread(", "TextureCache::StreamThread::~StreamThread(",
    "void TextureCache::StreamThread::loop(", "TextureCache::TextureCache(", "TextureCache::~TextureCache(",
    "void TextureCache::waitForAllStreamThreads(",
)
SCENARIOS = (
    "compiler-keeps-working", "compiler-prewarms", "compiler-stops-at-startup", "compiler-stops-before-wait",
    "textures-keep-working", "uploader-stops-at-startup", "uploader-stops-before-wait",
    "streamer-stops-at-startup", "streamer-stops-before-wait",
)


@unittest.skipUnless((RT64 / ".git").exists(), "RT64 submodule not initialized")
@unittest.skipUnless(shutil.which("g++") and shutil.which("git"), "g++ and git needed for the worker fixture")
class RT64WorkerThreadLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="aero-rt64-workers-")
        cls.addClassCleanup(cls.temporary.cleanup)
        tree = Path(cls.temporary.name)
        shaders = patched_file(RT64, "src/render/rt64_raster_shader_cache.cpp", tree)
        textures = patched_file(RT64, "src/render/rt64_texture_cache.cpp", tree)
        upload = method(textures, "void TextureCache::uploadThreadLoop(")
        upload = upload[upload.index("{") + 1:upload.index("if (!streamResultQueueCopy.empty())")]
        threads = [method(shaders, name) for name in SHADER_METHODS]
        threads += [method(textures, name) for name in TEXTURE_METHODS]
        source = (FIXTURES / "rt64_worker_threads.cpp").read_text(encoding="utf-8")
        source = source.replace("@PRODUCTION_THREADS@", "\n".join(threads))
        source = source.replace("@PRODUCTION_UPLOAD_WAIT@", upload)
        cpp = tree / "fixture.cpp"
        cpp.write_text(source, encoding="utf-8")
        cls.exe = tree / "fixture.exe"
        built = subprocess.run(
            ["g++", "-std=c++17", "-O1", "-pthread", "-I", str(FIXTURES), str(cpp), "-o", str(cls.exe)],
            capture_output=True, text=True)
        if built.returncode:
            raise RuntimeError(built.stderr)

    def test_workers_keep_serving_and_every_stop_ends_them(self):
        for scenario in SCENARIOS:
            with self.subTest(scenario=scenario):
                result = subprocess.run([str(self.exe), scenario], capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
