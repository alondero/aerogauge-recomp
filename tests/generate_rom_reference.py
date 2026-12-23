"""Translate the ROM without native replacements, for use as a test oracle."""
import argparse
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tomllib

TEXT_VRAM, TEXT_ROM = 0x80000400, 0x1000
OP_COPROCESSOR_0, OP_COPROCESSOR_1, OP_CACHE = 0x10, 0x11, 0x2F
FORMAT_SINGLE, FORMAT_DOUBLE = 16, 17
TRUNCATE_TO_LONG, CONVERT_TO_LONG = 0x09, 0x25


def original_name(vram, prefix):
    return f"{prefix}func_{vram:08X}"


def uses_processor_control(rom, function):
    """Report whether a body holds coprocessor 0 or cache instructions, which have no translation."""
    offset = function["vram"] - TEXT_VRAM + TEXT_ROM
    words = struct.unpack_from(f'>{function["size"] // 4}I', rom, offset)
    return any(word >> 26 in (OP_COPROCESSOR_0, OP_CACHE) for word in words)


def long_truncations(rom, functions):
    """Return the addresses of trunc.l instructions, which the recompiler does not decode."""
    found = []
    for function in functions:
        offset = function["vram"] - TEXT_VRAM + TEXT_ROM
        for index, word in enumerate(struct.unpack_from(f'>{function["size"] // 4}I', rom, offset)):
            if (word >> 26 == OP_COPROCESSOR_1 and word >> 21 & 31 in (FORMAT_SINGLE, FORMAT_DOUBLE)
                    and word & 63 == TRUNCATE_TO_LONG):
                found.append(function["vram"] + index * 4)
    return found


def substitute_long_truncations(rom, addresses):
    """Return a ROM whose trunc.l instructions read as cvt.l, which translates to the same registers."""
    patched = bytearray(rom)
    for address in addresses:
        last = address - TEXT_VRAM + TEXT_ROM + 3
        patched[last] = patched[last] & 0xC0 | CONVERT_TO_LONG
    return bytes(patched)


def restore_long_truncations(sources, addresses):
    """Give the substituted instructions back their truncation in the translated text."""
    remaining = set(addresses)
    for path in sources.glob("*.c"):
        text = path.read_text(encoding="utf-8")
        for address in sorted(remaining):
            pattern = re.compile(rf"(// 0x{address:08X}: )cvt(\.l\..*\n(?:.*\n){{0,4}}?.*= )CVT_L_")
            text, count = pattern.subn(r"\1trunc\2TRUNC_L_", text)
            if count:
                remaining.discard(address)
        path.write_text(text, encoding="utf-8")
    if remaining:
        raise ValueError("untranslated truncations: " + ", ".join(f"0x{a:08X}" for a in sorted(remaining)))


def reference_inputs(config, symbols, root, sources, with_sdk=False):
    """Return config and symbol text that restores every replaced ROM body.

    With with_sdk, functions the runtime provides are restored too."""
    patches = config["patches"]
    unsupported = sorted(patches.keys() - {
        "aero_mod_guards", "aero_native_replacements", "ignored", "stubs"})
    if unsupported:
        raise ValueError("reference translation cannot carry patches: " + ", ".join(unsupported))
    section, = symbols["section"]
    prefix = "jp_" if any(f["name"].startswith("jp_func_") for f in section["functions"]) else ""
    replaced = set(patches["aero_native_replacements"])
    known = {function["name"] for function in section["functions"]}
    if missing := sorted(replaced - known):
        raise ValueError("native replacements missing from symbols: " + ", ".join(missing))
    stubs = list(patches["stubs"])
    if with_sdk:
        rom = (root / config["input"]["rom_file_path"]).read_bytes()
        provided = [f for f in section["functions"] if f["name"] not in replaced
                    and "func_" not in f["name"] and f["name"] not in stubs]
        replaced |= {function["name"] for function in provided}
        stubs += [original_name(f["vram"], prefix) for f in provided if uses_processor_control(rom, f)]

    names = {function["name"]: original_name(function["vram"], prefix)
             if function["name"] in replaced else function["name"]
             for function in section["functions"]}
    functions = "".join(
        f'    {{ name = "{names[f["name"]]}", vram = 0x{f["vram"]:08x}, size = 0x{f["size"]:x} }},\n'
        for f in section["functions"])
    symbol_text = (f'[[section]]\nname = "{section["name"]}"\nrom = 0x{section["rom"]:X}\n'
                   f'vram = 0x{section["vram"]:08X}\nsize = 0x{section["size"]:X}\n\n'
                   f'functions = [\n{functions}]\n')
    config_text = (
        '[input]\n'
        f'output_func_path = {json.dumps(sources.as_posix())}\n'
        f'symbols_file_path = {json.dumps((sources.parent / "reference.syms.toml").as_posix())}\n'
        f'rom_file_path = {json.dumps((sources.parent / "reference.z64").as_posix())}\n\n'
        f'[patches]\nstubs = {json.dumps(stubs)}\n'
        f'ignored = {json.dumps([n for n in patches["ignored"] if n not in replaced])}\n')
    return config_text, symbol_text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recompiler", type=Path)
    parser.add_argument("config", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--with-sdk", action="store_true", help="translate the functions the runtime provides too")
    args = parser.parse_args()
    config_path = args.config.resolve()
    config = tomllib.loads(config_path.read_text(encoding="utf-8"))
    symbols = tomllib.loads(
        (config_path.parent / config["input"]["symbols_file_path"]).read_text(encoding="utf-8"))

    output = args.output.resolve()
    shutil.rmtree(output, ignore_errors=True)
    sources = output / "funcs"
    sources.mkdir(parents=True)
    config_text, symbol_text = reference_inputs(config, symbols, config_path.parent, sources, args.with_sdk)
    (output / "reference.toml").write_text(config_text, encoding="utf-8")
    (output / "reference.syms.toml").write_text(symbol_text, encoding="utf-8")
    rom = (config_path.parent / config["input"]["rom_file_path"]).read_bytes()
    truncations = long_truncations(rom, symbols["section"][0]["functions"])
    (output / "reference.z64").write_bytes(substitute_long_truncations(rom, truncations))
    subprocess.run([str(args.recompiler.resolve()), str(output / "reference.toml")],
                   cwd=output, check=True, stdout=subprocess.DEVNULL)
    restore_long_truncations(sources, truncations)
    (output / "stamp").write_text("", encoding="utf-8")


if __name__ == "__main__":
    main()
