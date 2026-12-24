import os
import pathlib
import shutil
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
HEADER = ROOT / "tests" / "differential.h"
COMPILER = os.environ.get("CC") or shutil.which("gcc")
ACCESSES = {
    "MEM_W": "(void)MEM_W({offset}, {base})",
    "MEM_H": "(void)MEM_H({offset}, {base})",
    "MEM_B": "(void)MEM_B({offset}, {base})",
    "MEM_HU": "(void)MEM_HU({offset}, {base})",
    "MEM_BU": "(void)MEM_BU({offset}, {base})",
    "SD": "SD(value, {offset}, {base})",
    "LD": "(void)LD({offset}, {base})",
    "do_lwl": "(void)do_lwl(rdram, value, {offset}, {base})",
    "do_lwr": "(void)do_lwr(rdram, value, {offset}, {base})",
    "do_swl": "do_swl(rdram, {offset}, {base}, value)",
    "do_swr": "do_swr(rdram, {offset}, {base}, value)",
}
VALID_ADDRESSES = (("4", "address"), ("index", "address"), ("delta", "address"), ("4", "loaded"), ("delta", "loaded"))
SOURCE = """#include "differential.h"
void access(uint8_t* rdram, gpr address, gpr value, int32_t loaded, uint32_t index, int32_t delta);
void access(uint8_t* rdram, gpr address, gpr value, int32_t loaded, uint32_t index, int32_t delta) {{
    (void)address; (void)value; (void)loaded; (void)index; (void)delta;
    {statement};
}}
"""


def compile_access(statement):
    return subprocess.run(
        [COMPILER, "-x", "c", "-std=gnu17", "-fsyntax-only", f"-I{ROOT / 'tests'}",
         f"-I{ROOT / 'lib/N64ModernRuntime/N64Recomp/include'}", "-"],
        input=SOURCE.format(statement=statement), capture_output=True, text=True, timeout=30)


@unittest.skipUnless(COMPILER, "needs a C compiler")
class GuestAddressGuardTest(unittest.TestCase):
    def test_every_memory_macro_is_covered(self):
        text = HEADER.read_text(encoding="utf-8")
        defined = {line.split("(")[0].split()[1] for line in text.splitlines()
                   if line.startswith("#define ") and "offset, reg" in line}
        self.assertEqual(defined - {"SIGN_EXTENDED_ADDRESS"}, set(ACCESSES))

    def test_valid_addresses_compile(self):
        for name, access in ACCESSES.items():
            for offset, base in VALID_ADDRESSES:
                with self.subTest(macro=name, offset=offset, base=base):
                    result = compile_access(access.format(offset=offset, base=base))
                    self.assertEqual(result.returncode, 0, result.stderr)

    def test_unsigned_32_bit_address_is_rejected(self):
        for name, access in ACCESSES.items():
            with self.subTest(macro=name):
                result = compile_access(access.format(offset="index", base="loaded"))
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("not compatible with any", result.stderr)


if __name__ == "__main__":
    unittest.main()
