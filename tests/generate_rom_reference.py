"""Translate the ROM without native replacements, for use as a test oracle."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tomllib


def original_name(vram, prefix):
    return f"{prefix}func_{vram:08X}"


def reference_inputs(config, symbols, root, sources):
    """Return config and symbol text that restores every replaced ROM body."""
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

    names = {function["name"]: original_name(function["vram"], prefix)
             if function["name"] in replaced else function["name"]
             for function in section["functions"]}
    functions = "".join(
        f'    {{ name = "{names[f["name"]]}", vram = 0x{f["vram"]:08x}, size = 0x{f["size"]:x} }},\n'
        for f in section["functions"])
    symbol_text = (f'[[section]]\nname = "{section["name"]}"\nrom = 0x{section["rom"]:X}\n'
                   f'vram = 0x{section["vram"]:08X}\nsize = 0x{section["size"]:X}\n\n'
                   f'functions = [\n{functions}]\n')
    source = config["input"]
    config_text = (
        f'[input]\nentrypoint = 0x{source["entrypoint"]:08X}\n'
        f'output_func_path = {json.dumps(sources.as_posix())}\n'
        f'symbols_file_path = {json.dumps((sources.parent / "reference.syms.toml").as_posix())}\n'
        f'rom_file_path = {json.dumps((root / source["rom_file_path"]).as_posix())}\n\n'
        f'[patches]\nstubs = {json.dumps(patches["stubs"])}\n'
        f'ignored = {json.dumps([n for n in patches["ignored"] if n not in replaced])}\n')
    return config_text, symbol_text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recompiler", type=Path)
    parser.add_argument("config", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    config_path = args.config.resolve()
    config = tomllib.loads(config_path.read_text(encoding="utf-8"))
    symbols = tomllib.loads(
        (config_path.parent / config["input"]["symbols_file_path"]).read_text(encoding="utf-8"))

    output = args.output.resolve()
    shutil.rmtree(output, ignore_errors=True)
    sources = output / "funcs"
    sources.mkdir(parents=True)
    config_text, symbol_text = reference_inputs(config, symbols, config_path.parent, sources)
    (output / "reference.toml").write_text(config_text, encoding="utf-8")
    (output / "reference.syms.toml").write_text(symbol_text, encoding="utf-8")
    subprocess.run([str(args.recompiler.resolve()), str(output / "reference.toml")],
                   cwd=output, check=True, stdout=subprocess.DEVNULL)
    (output / "stamp").write_text("", encoding="utf-8")


if __name__ == "__main__":
    main()
