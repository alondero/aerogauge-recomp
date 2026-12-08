#!/usr/bin/env python3
"""Validate a configured full-build tree that has no generated ROM output."""
import json
import platform
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ROM_BACKED_TESTS = {
    "car_lod",
    "car_lod_jp",
    "cheats_us",
    "cheats_jp",
    "controller_pak_rom_filesystem",
    "controller_pak_rom_filesystem_jp",
    "mod_guards_jp",
    "multiplayer_rom_input_us",
    "multiplayer_rom_input_jp",
    "race_intro",
    "race_intro_jp",
    "scene_scissor",
    "scene_scissor_jp",
    "vi_special_features",
}

DROP_WITH_VALUE = {"-o", "-MF", "-MT", "-MQ"}
DROP_EXACT = {"-c", "-MD", "-MMD"}
DROP_PREFIXES = ("-o", "-MF", "-MT", "-MQ", "/Fo")


def ctest_names(build: Path) -> set[str]:
    output = subprocess.check_output(
        ["ctest", "--test-dir", str(build), "--show-only=json-v1"],
        text=True,
    )
    return {test["name"] for test in json.loads(output).get("tests", [])}


def reject_rom_backed_tests(names: set[str], generated_output: bool) -> None:
    unexpected = sorted(set(names) & ROM_BACKED_TESTS)
    if unexpected and not generated_output:
        raise RuntimeError(
            "ROM-backed tests registered without generated ROM code: " + ", ".join(unexpected)
        )


def compile_command(build: Path, source_suffix: str) -> tuple[list[str], Path]:
    database = build / "compile_commands.json"
    if not database.is_file():
        raise RuntimeError(f"missing compile database: {database}")
    entries = json.loads(database.read_text(encoding="utf-8"))
    entry = next(
        (item for item in entries if item.get("file", "").replace("\\", "/").endswith(source_suffix)),
        None,
    )
    if entry is None:
        raise RuntimeError(f"no compile command for {source_suffix}")
    if "arguments" in entry:
        arguments = list(entry["arguments"])
    else:
        arguments = shlex.split(entry["command"], posix=(sys.platform != "win32"))
    return arguments, Path(entry["directory"])


def syntax_arguments(arguments: list[str]) -> list[str]:
    """Remove compile-output artifacts while preserving inputs and flags."""
    cleaned = []
    skip_next = False
    for argument in arguments:
        if skip_next:
            skip_next = False
            continue
        if argument in DROP_WITH_VALUE:
            skip_next = True
            continue
        if argument in DROP_EXACT:
            continue
        if any(argument.startswith(prefix) and argument != prefix for prefix in DROP_PREFIXES):
            continue
        cleaned.append(argument)
    return cleaned


def require_arm64_fp_policy(arguments: list[str], machine=None) -> None:
    machine = platform.machine() if machine is None else machine
    if machine.lower() in {"aarch64", "arm64"} and "-ffp-contract=off" not in arguments:
        raise RuntimeError("ARM64 compile command lost the directory floating-point contraction policy")


def syntax_check_main(build: Path, extra=()) -> None:
    arguments, directory = compile_command(build, "src/main.cpp")
    command = [*syntax_arguments(arguments), *extra, "-fsyntax-only"]
    result = subprocess.run(command, cwd=directory, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(
            "src/main.cpp syntax check failed"
            + (" with AERO_JAPAN_SUPPORT" if extra else "")
            + ":\n"
            + (result.stderr or result.stdout)
        )


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: test_cold_configure.py <build-directory>", file=sys.stderr)
        return 2
    build = Path(sys.argv[1])
    reject_rom_backed_tests(
        ctest_names(build),
        generated_output=(ROOT / "RecompiledFuncs").is_dir(),
    )
    arguments, _ = compile_command(build, "src/main.cpp")
    require_arm64_fp_policy(arguments)
    syntax_check_main(build)
    syntax_check_main(build, ["-DAERO_JAPAN_SUPPORT"])
    print("cold configure exposes no ROM-backed tests; main.cpp parses in both region modes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
