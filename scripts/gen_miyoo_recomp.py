#!/usr/bin/env python3
"""Generate the Miyoo Mini recompiler inputs from the checked-in USA symbols.

Usage: gen_miyoo_recomp.py <rom.z64> <outdir>

Reads aerogauge.syms.toml and the stubs/ignored lists of aerogauge.us.toml
(both written by gen_syms_toml.py) and writes, into <outdir>:

  aero.syms.toml      the same functions, libultra routes renamed hle_<name>
  aero.recomp.toml    N64Recomp config: stock game code, no desktop replacements
  aero_functable.c    every function by address, for calls through pointers
  aero_hle.h          declarations of the functions the handheld runtime provides
  aero_layout.h       boot layout constants

The desktop port runs recovered source in place of most game functions, with its
enhancements (widescreen, full-course geometry, haptics, cheats, mods) in it. The
handheld runs the retail code: it recompiles all of them from the ROM, under
their addresses, because N64Recomp skips known libultra names. Everything written
here is derived from the player's ROM layout and stays in the build tree.

NATIVE lists the game functions the runtime replaces: in miyoo/hh/hh_aero.c the
Controller Pak routines src/aero_pak.cpp replaces on desktop, and the
conversions to 64-bit integers, whose trunc.l the pinned N64Recomp cannot
translate (miyoo/hh/hh_recomp.c).

HOOKS holds the two patches the retail code needs on any cooperative host: the
scheduler audio-backlog recovery and the sound players' lost frame event, both
described in docs/reference/audio.md.
"""
import hashlib
import sys
import tomllib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SYMS = REPO / "aerogauge.syms.toml"
CONFIG = REPO / "aerogauge.us.toml"
ROM_SHA256 = "2cc529109b11b00289d87f693a40591ef260d1dc7c1129113966ba6ddb1be4a5"

NATIVE = ("aero_pak_status", "aero_pak_read", "aero_pak_write",
          "aero_double_to_s64", "aero_float_to_s64", "aero_double_to_u64", "aero_float_to_u64")

HOOKS = '''
[[patches.hook]]
func = "func_80065240"
before_vram = 0x80065240
text = "{ extern void hh_aero_sched_entry(recomp_context *); hh_aero_sched_entry(ctx); }"

[[patches.hook]]
func = "func_8006A3A0"
before_vram = 0x8006A3A0
text = "{ extern void hh_aero_take_event_entry(recomp_context *); hh_aero_take_event_entry(ctx); }"

[[patches.hook]]
func = "func_8006A27C"
before_vram = 0x8006A27C
text = "{ extern void hh_aero_post_event_entry(recomp_context *); hh_aero_post_event_entry(ctx); }"
'''


def is_libultra(name):
    return name.startswith("os") or name.startswith("__os")


def plan(section, patches):
    """Return (functions, stubs, ignored). Pure: no ROM or file access."""
    present = {f["name"] for f in section["functions"]}
    missing = sorted((set(NATIVE) | set(patches["ignored"])) - present)
    if missing:
        sys.exit(f"ERROR: expected functions absent from the symbols: {missing}")
    retail = set(patches["ignored"]) - set(NATIVE)
    stubbed = sorted(retail & set(patches["stubs"]))
    if stubbed:
        sys.exit(f"ERROR: functions both replaced and stubbed on desktop: {stubbed}")

    def handheld_name(name, vram):
        if is_libultra(name):
            return "hle_" + name
        return f"func_{vram:08X}" if name in retail else name

    funcs = [(handheld_name(f["name"], f["vram"]), f["vram"], f["size"]) for f in section["functions"]]
    ignored = sorted(name for name, _, _ in funcs if name.startswith("hle_") or name in NATIVE)
    stubs = [name for name in patches["stubs"] if name in present and not is_libultra(name)]
    return funcs, stubs, ignored


def load_inputs():
    section = tomllib.loads(SYMS.read_text(encoding="utf-8"))["section"][0]
    patches = tomllib.loads(CONFIG.read_text(encoding="utf-8"))["patches"]
    return section, patches


def toml_array(names):
    return "[\n" + "".join(f'    "{n}",\n' for n in names) + "]"


def outputs(section, patches, rom_path, rom_size):
    funcs, stubs, ignored = plan(section, patches)
    symbols = [
        "[[section]]",
        'name = ".text"',
        f"rom = {section['rom']:#x}",
        f"vram = {section['vram']:#010x}",
        f"size = {section['size']:#x}",
        "",
        "functions = [",
        *(f'    {{ name = "{name}", vram = {vram:#010x}, size = {size:#x} }},' for name, vram, size in funcs),
        "]",
        "",
    ]
    config = f'''[input]
symbols_file_path = "aero.syms.toml"
rom_file_path = "{Path(rom_path).resolve().as_posix()}"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"aero_hle.h\\""
functions_per_output_file = 40

[patches]
stubs = {toml_array(stubs)}
ignored = {toml_array(ignored)}
{HOOKS}'''
    table = [
        '#include "recomp.h"',
        '#include "funcs.h"',
        '#include "aero_hle.h"',
        "const struct hh_func_ent { uint32_t vram; recomp_func_t *fn; } hh_func_table[] = {",
        *(f"    {{ 0x{vram:08X}u, {name} }}," for name, vram, _ in sorted(funcs, key=lambda fn: fn[1])),
        "};",
        f"const unsigned hh_func_count = {len(funcs)};",
        "",
    ]
    hle = ["#pragma once", *(f"void {name}(uint8_t *rdram, recomp_context *ctx);" for name in ignored), ""]
    layout = [
        f"#define AERO_ENTRY 0x{section['vram']:08X}u",
        f"#define AERO_BOOT_ROM 0x{section['rom']:X}u",
        f"#define AERO_ROM_SIZE 0x{rom_size:X}u",
        "",
    ]
    return {
        "aero.syms.toml": "\n".join(symbols),
        "aero.recomp.toml": config,
        "aero_functable.c": "\n".join(table),
        "aero_hle.h": "\n".join(hle),
        "aero_layout.h": "\n".join(layout),
    }


def build(rom_path, out):
    rom = Path(rom_path).read_bytes()
    if hashlib.sha256(rom).hexdigest() != ROM_SHA256:
        sys.exit("ERROR: not AeroGauge (USA) in z64 byte order")
    section, patches = load_inputs()
    out.mkdir(parents=True, exist_ok=True)
    for name, text in outputs(section, patches, rom_path, len(rom)).items():
        (out / name).write_text(text, encoding="utf-8", newline="\n")
    funcs, stubs, ignored = plan(section, patches)
    print(f"gen_miyoo_recomp: {len(funcs)} functions, {len(ignored)} from the runtime, {len(stubs)} stubs")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    build(sys.argv[1], Path(sys.argv[2]))
