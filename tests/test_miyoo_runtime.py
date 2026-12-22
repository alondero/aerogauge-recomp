"""Build the Miyoo runtime around a small stand-in game and run it as a 32-bit PC program.

The stand-in uses AeroGauge's checked-in function map and no ROM data. It checks
the replaced libultra calls, the save devices, one drawn frame, and that sound
keeps playing while a slow frame is drawn. It does not run AeroGauge itself.
"""
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "tests/test_miyoo_runtime_game.c"
spec = importlib.util.spec_from_file_location("gen_miyoo_recomp", ROOT / "scripts/gen_miyoo_recomp.py")
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)

STAND_INS = ("func_80000400", "func_80000450", "func_800005C0", "func_80000610")


def can_link_32_bit():
    if not all(shutil.which(tool) for tool in ("gcc", "make", "bash")):
        return False
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "probe.c"
        source.write_text("int main(void) { return 0; }\n", encoding="utf-8")
        return subprocess.run(["gcc", "-m32", str(source), "-o", str(source.with_suffix(""))],
                              capture_output=True).returncode == 0


def synthetic_rom():
    rom = bytearray(0x800000)
    rom[0:4] = bytes.fromhex("80371240")
    rom[0x20:0x34] = b"AEROGAUGE".ljust(20)
    rom[0x3E] = ord("E")
    rom[0x1000:0x1004] = bytes.fromhex("00010203")
    rom[0x100000:0x100400] = bytes(i * 7 & 0xFF for i in range(0x400))
    return bytes(rom)


def write_generated_tree(gen, rom_path):
    section, patches = generator.load_inputs()
    funcs, _, ignored = generator.plan(section, patches)
    for name, text in generator.outputs(section, patches, rom_path, 0x800000).items():
        (gen / name).write_text(text, encoding="utf-8")
    recompiled = [(name, vram) for name, vram, _ in funcs if name not in ignored]
    (gen / "funcs").mkdir()
    (gen / "funcs/funcs.h").write_text(
        '#pragma once\n#include "recomp.h"\n'
        + "".join(f"void {name}(uint8_t *rdram, recomp_context *ctx);\n" for name, _ in recompiled), encoding="utf-8")
    (gen / "funcs/unreached.c").write_text(
        '#include "funcs.h"\nvoid hh_recomp_stub(uint32_t, recomp_context *);\n'
        + "".join(f"void {name}(uint8_t *rdram, recomp_context *ctx) {{ hh_recomp_stub(0x{vram:08X}u, ctx); }}\n"
                  for name, vram in recompiled if name not in STAND_INS), encoding="utf-8")
    shutil.copy(GAME, gen / "funcs/game.c")


@unittest.skipUnless(can_link_32_bit(), "gcc -m32, make and bash are required")
class MiyooRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.tree = Path(temporary.name)
        cls.rom = cls.tree / "synthetic.z64"
        cls.rom.write_bytes(synthetic_rom())
        (cls.tree / "gen").mkdir()
        write_generated_tree(cls.tree / "gen", cls.rom)
        build = subprocess.run(
            ["make", "-f", str(ROOT / "miyoo/hh/Makefile.handheld"), "GEN=gen", "PLAT=pc", "BUILD_DIR=build",
             "HH_VERSION=test", f"-j{os.cpu_count() or 1}"], cwd=cls.tree, capture_output=True, text=True)
        if build.returncode:
            raise AssertionError(build.stdout + build.stderr)

    def start(self, name, config=None, **settings):
        directory = self.tree / name
        save, frames = directory / "save", directory / "frames"
        save.mkdir(parents=True)
        frames.mkdir()
        if config:
            (directory / "aero_save").mkdir()
            (directory / "aero_save/debug.cfg").write_text(config, encoding="utf-8")
        environment = {key: value for key, value in os.environ.items() if not key.startswith("AERO_")}
        environment.update(AERO_SAVE_DIR=str(save), AERO_DUMP=str(frames), **settings)
        run = subprocess.run([str(self.tree / "build/aerogauge")], cwd=directory, env=environment,
                             capture_output=True, text=True, timeout=90)
        log = directory / "aero_save/console.log"
        output = run.stdout + run.stderr + (log.read_text(encoding="utf-8") if log.is_file() else "")
        return run.returncode, output, save, frames

    def run_game(self, name, config=None, **settings):
        status, output, save, frames = self.start(name, config, AERO_ROM=str(self.rom), **settings)
        self.assertEqual(status, 0, output)
        self.assertNotIn("FAIL ", output)
        self.assertIn("DONE\n", output)
        return output, save, frames

    @staticmethod
    def counts(output):
        words = next(line for line in output.splitlines() if line.startswith("COUNTS ")).split()[1:]
        return {name: int(value) for name, value in zip(words[::2], words[1::2])}

    def test_replaced_calls_saves_and_a_drawn_frame(self):
        output, save, frames = self.run_game("unpaced", AERO_NOPACE="1", AERO_EXIT_AT="300",
                                             AERO_PADSCRIPT="1:ar,30:n,60:")
        self.assertIn("PASS picture_in_the_frame_buffer", output)
        pak = (save / "mempak.mpk").read_bytes()
        self.assertEqual(len(pak), 32768)
        self.assertEqual(pak[100 * 32:100 * 32 + 4], bytes.fromhex("A0A1A2A3"))
        eeprom = (save / "eeprom.bin").read_bytes()
        self.assertEqual(eeprom[32:48], bytes(range(0xA0, 0xB0)))
        pictures = sorted(frames.glob("*.ppm"))
        self.assertTrue(pictures)
        pixels = pictures[-1].read_bytes()
        self.assertEqual(pixels[-3:], bytes([0, 255, 0]))

    def test_sound_continues_while_a_slow_frame_is_drawn(self):
        output, _, _ = self.run_game("paced", AERO_GFXDELAY="50", AERO_EXIT_AT="240", AERO_PADSCRIPT="1:arn")
        counts = self.counts(output)
        self.assertGreater(counts["sound_while_drawing"], 30)
        self.assertGreaterEqual(counts["sound"], counts["vi"] * 9 // 10)
        self.assertEqual(counts["main_ran_while_drawing"], 0)
        self.assertGreater(counts["tasks_while_drawing"], 30)

    def test_debug_file_names_reach_the_settings(self):
        output, _, _ = self.run_game("config", config="exit_at=90\npadscript=1:arn\nAERO_NOPACE=1\nBad-Name=1\n")
        self.assertIn("debug.cfg: AERO_EXIT_AT=90", output)
        self.assertIn("EXIT_AT 90 reached", output)
        self.assertNotIn("Bad-Name", output)

    def test_a_rom_with_the_right_title_and_wrong_contents_is_refused(self):
        card = self.tree / "card"
        card.mkdir()
        shutil.copy(self.rom, card / "renamed.z64")
        status, output, _, _ = self.start("refused", AERO_CARD_ROOT=str(card))
        self.assertNotEqual(status, 0)
        self.assertIn("not the USA one this port is built for (SHA-1", output)
        self.assertNotIn("PASS ", output)


if __name__ == "__main__":
    unittest.main()
