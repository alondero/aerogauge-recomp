#!/usr/bin/env python3
"""Generate the runtime-addressed whole-ROM syms.toml + us.toml for AeroGauge (USA).

Model: the ROM+symbols mode supported by N64Recomp — ONE contiguous .text section
at rom=0x1000 / vram=0x80000400 (the ROM-header entrypoint), functions listed with
name/vram/size, absolute addressing, no relocs.

There is no checked-in disassembly for this ROM, so this script derives function
boundaries from the ROM itself:

  * Measured code extent during ROM analysis; see
    docs/reference/rom.md: CPU text is
    contiguous at ROM 0x1000..~0x7F4C0. Every jal located inside that window targets
    inside it (zero out-of-window targets), after which instruction decoding turns to
    data/RSP-ucode noise. The tail (last ~0x100) is the CP0 exception handler.
  * Function STARTS = the real entrypoint trampoline (0x80000400), its static jr
    targets (see BOOT_EXTRA below), every in-window jal target, plus every
    `addiu $sp,$sp,-N` prologue that immediately follows a function terminator
    (jr + delay slot, or nop padding) — the standard IDO function-boundary signal.
    Sizes span to the next start (oversize is harmless; branches stay internal).
  * PRE-STUBS: functions containing CP0/cache instructions (the libultra kernel layer
    ultramodern replaces wholesale) and functions whose branches escape their derived
    range (mis-split shared-tail code) are emitted as `stubs` so the whole-ROM
    recompile succeeds. Region-specific force_stub.txt / force_stub.jp.txt add
    hand-curated entries on top (one name per line, '#' comments) — the iteration
    loop for recompiler errors.

Usage:  python scripts/gen_syms_toml.py    (from the repo root; reads the ROM +
        force_stub.txt, writes aerogauge.syms.toml + aerogauge.us.toml)
"""
import struct
import sys
import argparse
import hashlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ROM_FILE = REPO / "AeroGauge (USA).z64"
OUT_SYMS = REPO / "aerogauge.syms.toml"
OUT_CFG = REPO / "aerogauge.us.toml"
FORCE_STUB = REPO / "force_stub.txt"

ENTRY = 0x80000400
SECTION_ROM = 0x1000
CODE_ROM_END = 0x7F4C0


def rom_to_vram(off):
    return ENTRY + (off - SECTION_ROM)


def vram_to_rom(v):
    return SECTION_ROM + (v - ENTRY)


LIBULTRA_NAMES = {
    0x80070290: "__osInitialize_common",
    0x80067BB0: "osCreateThread",
    0x80067D00: "osStartThread",
    0x80070520: "osSetThreadPri",
    0x80065E30: "osCreateMesgQueue",
    0x800686D0: "osSendMesg",
    0x80066090: "osRecvMesg",
    0x8006FD30: "osJamMesg",
    0x8006AE00: "osSetEventMesg",
    0x8006FBC0: "osViSetEvent",
    0x8006FB50: "osViSetMode",
    0x8006CAA0: "osViSetSpecialFeatures",
    0x8006FE80: "osViSwapBuffer",
    0x8006FCB0: "osViGetCurrentFramebuffer",
    0x8006FCF0: "osViGetNextFramebuffer",
    0x8006CC60: "osViBlack",
    0x80077FA0: "osGetThreadPri",
    0x80070600: "osCreatePiManager",
    0x80065F10: "osPiStartDma",
    0x80067EB0: "osVirtualToPhysical",
    0x80065E60: "osInvalDCache",
    0x80078670: "osWritebackDCache",
    0x80076D10: "osGetCount",
    0x80076F24: "osSetTime",
    0x80067990: "osAiSetFrequency",
    0x80067F30: "osAiSetNextBuffer",
    0x80067FE0: "osAiGetLength",
    0x8006F7F0: "osCreateViManager",
    0x80074160: "osSetTimer",
    0x8006FFEC: "osSpTaskLoad",
    0x8007017C: "osSpTaskStartGo",
    0x80070270: "osSpTaskYield",
    0x8006FC30: "osSpTaskYielded",
    0x800701C0: "osDpSetNextBuffer",
    0x8006AEE0: "osContInit",
    0x8006C800: "osGetTime",
    0x8006B220: "osContStartReadData",
    0x8006B2AC: "osContGetReadData",
    0x8006DE40: "osEepromProbe",
    0x8006DEE0: "osEepromRead",
    0x800775C0: "osEepromWrite",
    0x8006E2F0: "osEepromLongRead",
    0x8006E200: "osEepromLongWrite",
    0x8006E83C: "osMotorInit",
    0x8006E380: "osMotorStop",
    0x8006E520: "osMotorStart",
}

NATIVE_NAMES = {
    0x800742F0: "aero_pak_status",
    0x80075290: "aero_pak_read",
    0x80077260: "aero_pak_write",

    0x8006BA60: "guPerspectiveF",
    0x80007150: "aeroRegisterTrackSections",
    0x80007310: "aeroRegisterZoneObjects",
}

ENTRY_REPLACEMENTS = (
    (0x80007538, 0x80007980, "aero_update_car_visibility"),
    (0x8005A034, 0x8005A38C, "aero_rebuild_car_model"),
    (0x8005A2D4, 0x8005A660, "aero_update_car_animation"),
    (0x800227E4, 0x80023238, "aero_build_scene_viewport"),
)

PATCH_BLOCKS = """
# Developer warp menu hook (src/aero_warp.c; see docs/reference/runtime.md). Hooked at the entry of the top-level
# per-frame scene driver func_80015C8C (called every frame from the main game thread's
# loop func_800658FC): it copies the scene request 0x8013FF84 into the current scene
# 0x8013FF80 and jump-tables (0x800969C0, 10 scenes) to the active scene's runner. The
# entry hook lets a pending warp perform the menu's own race-launch stores (race-param
# block 0x8013FF90 + RACE confirm side effects) before this frame's request is consumed.
# (NOT func_80015FD0 — that is merely the RACE scene's runner, case 5 of the table, so a
# hook there goes silent in every other scene.)
[[patches.hook]]
func = "func_80015C8C"
before_vram = 0x80015C8C
text = "extern void aero_warp_tick(uint8_t*, recomp_context*); aero_warp_tick(rdram, ctx);"

# Developer save-state hook (src/aero_savestate.c; see docs/reference/runtime.md). Same per-frame scene driver as
# the warp (it runs every frame in every scene), one instruction past the warp hook:
# N64Recomp rejects two hooks on the exact same vram, and 0x80015C90 is still the
# frame-boundary entry. Snapshots/restores rdram[0..8MiB) on an F7/F8 or AERO_STATE_LOAD
# request; native in src/aero_savestate.c.
[[patches.hook]]
func = "func_80015C8C"
before_vram = 0x80015C90
text = "extern void aero_savestate_tick(uint8_t*, recomp_context*); aero_savestate_tick(rdram, ctx);"

# Widescreen 1P-HUD pinning (src/aero_hud_widescreen.c; see docs/reference/renderer.md). AeroGauge's HUD has no
# static per-element draw calls to bracket: the 2D dispatcher func_80022408 walks object
# lists and calls per-object handlers indirectly, and those handlers mix LEFT and RIGHT
# elements inside a single call (func_80018EA0 draws TEMP right + GLPS left), so no call
# boundary separates them. The whole dispatcher is bracketed instead: the entry hook
# latches the DL write cursor (holder 0x8016C508); the epilogue hook (before_vram
# 0x80022680, after every child handler has appended, before the register restores)
# post-processes the emitted range --
#   1. re-emits it with RT64 rect-align + wide-scissor brackets around runs of texrects,
#      each rect classified LEFT/RIGHT/centred by its own coordinates (race scene only);
#   2. shifts the speedo needle's G_MTX translate.x (matrix-rotated geometry that a
#      rect-align cannot carry), pinpointed by its G_DL -> static mesh 0x800995C0.
# Scaled/tagged so the whole pass is a no-op at 4:3 / hr_option Original.
[[patches.hook]]
func = "func_80022408"
before_vram = 0x80022408
text = "extern void aero_ws_hud_scan_begin(uint8_t*, recomp_context*); aero_ws_hud_scan_begin(rdram, ctx);"

[[patches.hook]]
func = "func_80022408"
before_vram = 0x80022680
text = "extern void aero_ws_hud_frame_end(uint8_t*, recomp_context*); aero_ws_hud_frame_end(rdram, ctx);"

# Recovered race-intro drawing in src/aero_race_intro.c. Keep the
# original entry symbols in the overlay table, including the indirect callback.
[[patches.hook]]
func = "func_8000D708"
text = "extern void aero_intro_draw_ticker(uint8_t*, recomp_context*); aero_intro_draw_ticker(rdram, ctx); return;"

[[patches.hook]]
func = "func_8000D97C"
text = "extern void aero_intro_draw_banner(uint8_t*, recomp_context*); aero_intro_draw_banner(rdram, ctx); return;"

[[patches.hook]]
func = "func_800191FC"
text = "extern void aero_intro_draw_overlays(uint8_t*, recomp_context*); aero_intro_draw_overlays(rdram, ctx); return;"

# Championship replay results (modes 9/10, func_800191FC -> func_8001C030).
# One range covers every per-round page (8001C29C) and the final points table
# (8001C758), including their background/scissor. The race scene/phase gate
# remains active during this replay, so coordinate classification splits rows.
# ROM: entry dereferences a0; local cursor is sp+0x58, committed at 8001C24C.
[[patches.hook]]
func = "func_8001C030"
before_vram = 0x8001C030
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));"

[[patches.hook]]
func = "func_8001C030"
before_vram = 0x8001C250
text = "extern void aero_ws_message_end(uint8_t*, gpr); aero_ws_message_end(rdram, MEM_W(0x58, ctx->r29));"

# Central race announcements. Capture their original DL ranges, without inserting
# commands while the ROM still owns stack-local cursors. End hooks run after the
# final cursor store and before register restores (ROM-disassembled).
[[patches.hook]]
func = "func_8001AB94"
before_vram = 0x8001AB94
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));"

[[patches.hook]]
func = "func_8001AB94"
before_vram = 0x8001AC54
text = "extern void aero_ws_message_end(uint8_t*, gpr); aero_ws_message_end(rdram, MEM_W(0x3C, ctx->r29));"

# WRONG WAY text and arrow sprite.
[[patches.hook]]
func = "func_8001AC64"
before_vram = 0x8001AC64
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));"

[[patches.hook]]
func = "func_8001AC64"
before_vram = 0x8001ADB0
text = "extern void aero_ws_message_end(uint8_t*, gpr); aero_ws_message_end(rdram, MEM_W(0x3C, ctx->r29));"

# TIME OVER / GAME OVER / RETIRE / TIME UP.
[[patches.hook]]
func = "func_80019508"
before_vram = 0x80019508
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));"

[[patches.hook]]
func = "func_80019508"
before_vram = 0x8001961C
text = "extern void aero_ws_message_end(uint8_t*, gpr); aero_ws_message_end(rdram, MEM_W(0x24, ctx->r29));"

# Only the announcement tails of the mixed timer handler: FINAL LAP / N LAPS
# LEFT, and time-trial lap ordinal + time. All early exits converge at A724.
[[patches.hook]]
func = "func_8001A020"
before_vram = 0x8001A390
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0x94, ctx->r29));"

[[patches.hook]]
func = "func_8001A020"
before_vram = 0x8001A5A0
text = "extern void aero_ws_message_begin(uint8_t*, gpr); aero_ws_message_begin(rdram, MEM_W(0x94, ctx->r29));"

[[patches.hook]]
func = "func_8001A020"
before_vram = 0x8001A724
text = "extern void aero_ws_message_end(uint8_t*, gpr); aero_ws_message_end(rdram, MEM_W(0x94, ctx->r29));"

# Accelerator-only Boost Start + button-operated race Turbo (src/aero_turbo_boost.c).
# Hooked in both local vehicle-input callbacks immediately after func_8005C9E4
# maps the configured physical buttons/stick into semantic car controls at +0x40.
# Boost Start reads those semantic controls; race Turbo reads the raw N64 R button
# from the respective pad block, so the drift action is never consumed. This preserves
# custom bindings; the ROM retains boost physics and heat handling.
# Disabled by default; persisted in enhancements.json or overridden by AERO_EASY_TURBO=1.
[[patches.hook]]
func = "func_8005C750"
before_vram = 0x8005C7A8
text = "extern void aero_turbo_boost_tick(uint8_t*, recomp_context*); aero_turbo_boost_tick(rdram, ctx);"

[[patches.hook]]
func = "func_8005C878"
before_vram = 0x8005C8D0
text = "extern void aero_turbo_boost_tick(uint8_t*, recomp_context*); aero_turbo_boost_tick(rdram, ctx);"

# Port haptics observe the ROM's collision damage, after every branch has stored
# car+0x24, immediately before it is accumulated into damage at 0x80058B00.
[[patches.hook]]
func = "func_80058114"
before_vram = 0x80058AD8
text = "extern void aero_haptics_race_tick(uint8_t*, recomp_context*); aero_haptics_race_tick(rdram, ctx);"

# Cheats run on the game thread, after collision haptics and after sorting the
# complete standings table but before the ROM assigns unique vehicle ranks.
[[patches.hook]]
func = "func_80058114"
before_vram = 0x80058ADC
text = "extern void aero_cheat_damage(uint8_t*, recomp_context*); aero_cheat_damage(rdram, ctx);"

[[patches.hook]]
func = "func_8001CF48"
before_vram = 0x8001D120
text = "extern void aero_cheat_standings(uint8_t*, recomp_context*); aero_cheat_standings(rdram, ctx);"

[[patches.hook]]
func = "func_80015C8C"
text = "extern void aero_haptics_frame(uint8_t*, recomp_context*); aero_haptics_frame(rdram, ctx);"

# Scheduler audio-backlog recovery (src/aero_audio_sched.c). func_80065240 is the
# stock libultra __scSchedule: it reads doAudio at OSSched+0x280 (0x8006525C), takes
# the audio list head at +0x264 (0x8006526C) and clears doAudio (0x800652A8);
# __scAppendList func_800650D8 sets doAudio at 0x8006510C. The entry hook restarts a
# queued audio task that the stock one-start-per-append rule would strand.
[[patches.hook]]
func = "func_80065240"
before_vram = 0x80065240
text = "extern void aero_audio_sched_schedule(uint8_t*, recomp_context*); aero_audio_sched_schedule(rdram, ctx);"

"""

BOOT_EXTRA = [0x80000400, 0x80000450, 0x800653F0]

INDIRECT_STARTS = [
    0x80002028,
    0x8000DFD0,
    0x80009D70,
    0x8000E090,
    0x8000F920,
    0x8000FAFC,
    0x8000FCD0,
    0x800013A0,
    0x80007BB0,
    0x80007D08,
    0x80007FA0,
    0x8000D148,
    0x80018E90,
    0x8005C95C,
    0x8007A4E8,
]


def main():
    global ROM_FILE, OUT_SYMS, OUT_CFG, CODE_ROM_END, FORCE_STUB
    global LIBULTRA_NAMES, NATIVE_NAMES, BOOT_EXTRA, INDIRECT_STARTS, PATCH_BLOCKS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--region", choices=("us", "jp"), default="us")
    parser.add_argument("--rom", type=Path)
    args = parser.parse_args()
    japanese = args.region == "jp"
    if japanese:
        import japan_rev_a as profile
        FORCE_STUB = REPO / "force_stub.jp.txt"
        ROM_FILE = REPO / "AeroGauge (Japan) (Rev A).z64"
        OUT_SYMS = REPO / "aerogauge.jp.syms.toml"
        OUT_CFG = REPO / "aerogauge.jp.toml"
        CODE_ROM_END = 0x7F250
        LIBULTRA_NAMES = profile.LIBULTRA_NAMES
        NATIVE_NAMES = profile.NATIVE_NAMES
        BOOT_EXTRA = profile.BOOT_EXTRA
        INDIRECT_STARTS = profile.INDIRECT_STARTS
        PATCH_BLOCKS = profile.PATCH_BLOCKS
    if args.rom:
        ROM_FILE = args.rom
    if not ROM_FILE.exists():
        sys.exit(f"missing ROM: {ROM_FILE}")
    rom = ROM_FILE.read_bytes()
    if len(rom) != 8 * 1024 * 1024:
        sys.exit("Expected an 8 MiB AeroGauge ROM")
    if rom[:4] == bytes.fromhex("37804012"):
        rom = bytes(x for pair in zip(rom[1::2], rom[::2]) for x in pair)
    elif rom[:4] == bytes.fromhex("40123780"):
        rom = bytes(x for word in zip(rom[3::4], rom[2::4], rom[1::4], rom[::4]) for x in word)
    expected = ("1abff752862450bbfd3cfbb75b1c217daa57f524bee65f14ae436519a615368a" if japanese
                else "2cc529109b11b00289d87f693a40591ef260d1dc7c1129113966ba6ddb1be4a5")
    if hashlib.sha256(rom).hexdigest() != expected:
        sys.exit(f"ROM does not match the supported {args.region} revision")
    if japanese:
        for _, address, instruction, _ in profile.HOOKS:
            if address is not None and struct.unpack_from(">I", rom, vram_to_rom(address))[0] != instruction:
                sys.exit(f"Japanese hook instruction mismatch at {address:#x}")
    normalized_path = REPO / ("AeroGauge (Japan) (Rev A).z64" if japanese else "AeroGauge (USA).z64")
    if not normalized_path.exists() or normalized_path.read_bytes() != rom:
        normalized_path.write_bytes(rom)

    def word(off):
        return struct.unpack(">I", rom[off:off + 4])[0]

    lo, hi = SECTION_ROM, CODE_ROM_END
    vlo, vhi = rom_to_vram(lo), rom_to_vram(hi)

    starts = set(BOOT_EXTRA) | set(INDIRECT_STARTS)
    for off in range(lo, hi, 4):
        w = word(off)
        if (w >> 26) == 3:
            t = 0x80000000 | ((w & 0x03FFFFFF) << 2)
            if vlo <= t < vhi:
                starts.add(t)
    def is_jr(w):
        return (w >> 26) == 0 and (w & 0x3F) == 8
    for off in range(lo + 8, hi, 4):
        w = word(off)
        if (w >> 16) == 0x27BD and (w & 0x8000):
            if word(off - 4) == 0 or is_jr(word(off - 8)):
                starts.add(rom_to_vram(off))

    starts = sorted(starts)

    funcs = []
    auto_stubs = set()
    for i, v in enumerate(starts):
        end_v = starts[i + 1] if i + 1 < len(starts) else vhi
        size = end_v - v
        name = LIBULTRA_NAMES.get(v) or NATIVE_NAMES.get(v) or ("jp_func_%08X" if japanese else "func_%08X") % v
        cop0 = False
        branch_out = False
        for off in range(vram_to_rom(v), vram_to_rom(end_v), 4):
            w = word(off)
            op = w >> 26
            if op == 0x10 or op == 0x2F:
                cop0 = True
            is_branch = op in (4, 5, 6, 7, 0x14, 0x15, 0x16, 0x17)
            if op == 1 and ((w >> 16) & 0x1F) in (0, 1, 2, 3, 0x10, 0x11, 0x12, 0x13):
                is_branch = True
            if is_branch:
                imm = struct.unpack(">h", struct.pack(">H", w & 0xFFFF))[0]
                tgt = rom_to_vram(off) + 4 + imm * 4
                if not (v <= tgt < end_v):
                    branch_out = True
        if cop0 or branch_out:
            auto_stubs.add(name)
        funcs.append((name, v, size))


    force = set()
    if FORCE_STUB.exists():
        for line in FORCE_STUB.read_text().splitlines():
            line = line.split("#", 1)[0].strip()
            if line:
                force.add(line)
    known = {n for n, _, _ in funcs}
    unknown_force = force - known
    if unknown_force:
        raise SystemExit(f"{FORCE_STUB.name}: names not in the {args.region} function map: {sorted(unknown_force)}")
    stubs = sorted(((auto_stubs | force) & known)
                   - set(LIBULTRA_NAMES.values()) - set(NATIVE_NAMES.values()))

    with OUT_SYMS.open("w", newline="\n", encoding="utf-8") as f:
        f.write("# Autogenerated by scripts/gen_syms_toml.py -- DO NOT EDIT BY HAND.\n")
        f.write("# Runtime-addressed whole-ROM symbols for ultramodern/librecomp.\n")
        f.write("# Source: jal-target + prologue scan of the ROM (no splat project exists).\n")
        f.write("[[section]]\n")
        f.write('name = ".text"\n')
        f.write(f"rom = 0x{SECTION_ROM:X}\n")
        f.write(f"vram = 0x{ENTRY:08X}\n")
        f.write(f"size = 0x{hi - lo:X}\n\n")
        f.write("functions = [\n")
        for name, v, size in funcs:
            f.write(f'    {{ name = "{name}", vram = 0x{v:08x}, size = 0x{size:x} }},\n')
        f.write("]\n")

    with OUT_CFG.open("w", newline="\n", encoding="utf-8") as f:
        f.write("# AUTOGENERATED by scripts/gen_syms_toml.py -- DO NOT EDIT BY HAND.\n")
        f.write("# Whole-ROM recompile config (ROM+syms mode; see the script docstring).\n")
        f.write("# Run (see BUILDING.md step 3):\n")
        f.write("#   cmake --build build --target N64RecompCLI\n")
        f.write(f"#   ./build/lib/N64ModernRuntime/librecomp/N64Recomp/N64Recomp {OUT_CFG.name}\n\n")
        f.write("[input]\n")
        f.write(f"entrypoint = 0x{ENTRY:08X}\n")
        f.write(f'output_func_path = "{"RecompiledFuncsJP" if japanese else "RecompiledFuncs"}"\n')
        f.write(f'symbols_file_path = "{OUT_SYMS.name}"\n')
        f.write(f'rom_file_path = "{normalized_path.name}"\n\n')
        f.write("[patches]\n")
        glyph = "jp_func_8002025C" if japanese else "func_8001F998"
        f.write(f'aero_mod_guards = ["{glyph}"]\n')
        f.write("stubs = [\n")
        for n in stubs:
            f.write(f'    "{n}",\n')
        f.write("]\n")
        f.write("ignored = [\n")
        for n in sorted(n for n in NATIVE_NAMES.values() if n in known):
            f.write(f'    "{n}",\n')
        f.write("]\n")
        f.write("\n# Whole-function native replacements. See src/aero_car_lod.c and src/aero_scene_scissor.c.\n")
        for us_entry, jp_entry, native in ENTRY_REPLACEMENTS:
            entry = jp_entry if japanese else us_entry
            name = f'{"jp_" if japanese else ""}func_{entry:08X}'
            f.write("\n[[patches.hook]]\n")
            f.write(f'func = "{name}"\n')
            f.write(f"before_vram = 0x{entry:08X}\n")
            f.write(f'text = "extern void {native}(uint8_t*, recomp_context*); {native}(rdram, ctx); return;"\n')
        f.write(PATCH_BLOCKS.rstrip() + "\n")

    n_auto = len(auto_stubs & known)
    named = sorted(n for n in LIBULTRA_NAMES.values() if n in known)
    missing_named = sorted((set(LIBULTRA_NAMES.values()) | set(NATIVE_NAMES.values())) - known)
    if missing_named:
        print(f"WARNING: LIBULTRA_NAMES/NATIVE_NAMES vram not a derived function start: {missing_named}")
    print(f"hook-named (toml ignored): {sorted(n for n in NATIVE_NAMES.values() if n in known)}")
    print(f"functions: {len(funcs)}  (jal+prologue-derived)")
    print(f"libultra-named: {len(named)}  {named}")
    print(f"stubs: {len(stubs)}  (auto CP0/branch-out: {n_auto}, {FORCE_STUB.name}: {len(force & known)})")
    print(f"wrote {OUT_SYMS.name} + {OUT_CFG.name}")


if __name__ == "__main__":
    main()
