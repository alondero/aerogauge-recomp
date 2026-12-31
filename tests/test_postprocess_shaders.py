"""Compile every scene effects pass for Vulkan and Direct3D 12 and reject what Adreno drivers refuse."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.test_shader_endian_swap import (OP_BITWISE_OR, RT64_SRC, SHADERS, dxc_command, dxc_environment,
                                           opcodes_of)

SOURCE = SHADERS / "SceneEffectsPS.hlsl"
BUILD = RT64_SRC.parent / "CMakeLists.txt"
PASSES = ("BRIGHT_PASS", "DOWN_PASS", "UP_PASS", "COMPOSE_PASS")
SPIRV_OPTIONS = ("-spirv", "-fspv-target-env=vulkan1.0", "-fvk-use-dx-layout")
SPIRV_MAGIC = b"\x03\x02\x23\x07"
DXIL_MAGIC = b"DXBC"
MOST_PUSH_CONSTANT_BYTES = 128
FLOATS = {"float": 1, "float2": 2, "float3": 3, "float4": 4}


class SceneEffectsShaderTests(unittest.TestCase):
    def setUp(self):
        if not SOURCE.is_file():
            self.fail("the RT64 scene effects patch is not applied")
        self.tool = dxc_command()
        if self.tool is None:
            self.skipTest("the dxc submodule has no build for this host architecture")

    def compile(self, name, options):
        binary, library = self.tool
        with tempfile.TemporaryDirectory(prefix="aero-scene-effects-") as temporary:
            output = Path(temporary) / "shader.bin"
            result = subprocess.run(
                [str(binary), "-I", str(RT64_SRC), "-E", "PSMain", "-T", "ps_6_3", "-WX", "-Wno-ignored-attributes", "-D", name, *options,
                 str(SOURCE), "/Fo", str(output)],
                capture_output=True, text=True, env=dxc_environment(library))
            self.assertEqual(result.returncode, 0, f"{name}: {result.stderr}")
            return output.read_bytes()

    def test_the_build_compiles_every_pass(self):
        built = re.findall(r'SceneEffectsPS\.hlsl" "[^"]+" "-D (\w+)"', BUILD.read_text(encoding="utf-8"))
        self.assertEqual(sorted(built), sorted(PASSES))

    def test_vulkan(self):
        validator = shutil.which("spirv-val")
        for name in PASSES:
            for extra in ((), ("-O0",)):
                with self.subTest(shader=name, options=extra):
                    code = self.compile(name, SPIRV_OPTIONS + extra)
                    self.assertTrue(code.startswith(SPIRV_MAGIC))
                    self.assertNotIn(OP_BITWISE_OR, opcodes_of(code))
                    if validator:
                        checked = subprocess.run([validator, "--target-env", "vulkan1.0", "--relax-block-layout", "-"],
                                                 input=code, capture_output=True)
                        self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_direct3d(self):
        for name in PASSES:
            with self.subTest(shader=name):
                self.assertTrue(self.compile(name, ()).startswith(DXIL_MAGIC))

    def test_constants_fit_every_vulkan_device(self):
        header = (RT64_SRC / "shared/rt64_scene_effects.h").read_text(encoding="utf-8")
        fields = re.findall(r"^\s+(float[234]?) \w+;", header, re.M)
        self.assertGreater(len(fields), 0)
        self.assertLessEqual(4 * sum(FLOATS[kind] for kind in fields), MOST_PUSH_CONSTANT_BYTES)


if __name__ == "__main__":
    unittest.main()
