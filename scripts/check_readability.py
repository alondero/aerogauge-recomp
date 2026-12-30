#!/usr/bin/env python3
"""Check that recovered game code names functions, addresses and offsets.

Rules, applied to the hand-written sources in src/:

  function-name  a function is named after its address
  raw-address    a guest address is written outside the address map headers
  literal-offset a guest memory access uses a number as its offset
  placeholder    a name only restates an offset (SETUP_FIELD_1A)
  duplicate      one address has two names in the address map

Anything that cannot be named yet is listed with its reason in
scripts/readability_exceptions.toml. Usage: python -B scripts/check_readability.py [--summary]
"""

import argparse
import collections
import re
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src"
EXCEPTIONS = ROOT / "scripts" / "readability_exceptions.toml"
GENERATOR = ROOT / "scripts" / "gen_syms_toml.py"

ADDRESS_MAP = ("aero_guest_functions.h", "aero_guest_globals.h", "aero_guest_assets.h")
NOT_GAME_CODE = ("aspMain.cpp", "stub_renderer.cpp", "aero_texture_pack.cpp")
RULES = ("function-name", "raw-address", "literal-offset", "placeholder", "duplicate")

NUMBER = r"(?:0[xX][0-9A-Fa-f]+|\d+)[uU]?[lL]*"
ADDRESS_NAMED = re.compile(r"\b\w*?(?:(?:func|sub|FUN|fn|loc)_[0-9A-Fa-f]{6,8}|_8[0-9A-Fa-f]{7})\b")
SEGMENT_NAMED = re.compile(r'"(aero_\w*_(?=[0-9a-f]*[a-f])(?=[0-9a-f]*\d)[0-9a-f]{4,8})"')
HEX_WORD = re.compile(r"\b0[xX]([0-9A-Fa-f]{8})[uU]?\b")
REGIONAL = re.compile(r"\bAERO_(?:GUEST|GUEST_US|GUEST_JP|ADDR|BRANCH)\(\s*0[xX][0-9A-Fa-f]{5,8}")
PLACEHOLDER = re.compile(r"\b(?:[A-Z][A-Z0-9_]*_)?(?:FIELDS?|UNKNOWN|UNK|WORD|HALF|BYTE)_[0-9A-F]{1,6}\b"
                         r"|\b[A-Z][A-Z0-9_]*_UNKNOWN\w*\b")
DEFINITION = re.compile(r"#define (\w+)\s+AERO_GUEST(?:_US|_JP)?\(([^)]*)\)")

ACCESSORS = {
    r"MEM_(?:W|H|HU|B|BU)": 0,
    r"ADD32": 1,
    r"aero_guest_(?:load|store)_(?:f32|f64|vector)": 2,
    r"aero_car_f32": 2,
    r"aero_add_to_field": 2,
}
ACCESS = re.compile(r"\b(?:" + "|".join(f"({name})" for name in ACCESSORS) + r")\(")
OFFSET_ARGUMENT = tuple(ACCESSORS.values())


def arguments(text, start):
    depth, begin, found = 1, start, []
    for position in range(start, len(text)):
        character = text[position]
        if character in "([{":
            depth += 1
        elif character in ")]}":
            depth -= 1
            if depth == 0:
                found.append(text[begin:position].strip())
                return found
        elif character == "," and depth == 1:
            found.append(text[begin:position].strip())
            begin = position + 1
    return found


def is_address(word):
    return (0x80000000 <= word < 0x80800000 or 0xA0000000 <= word < 0xB0000000
            or 0x01000000 < word < 0x01020000 or 0x02000000 < word < 0x02020000)


def findings_in(name, text):
    def line(position):
        return text.count("\n", 0, position) + 1

    for match in ADDRESS_NAMED.finditer(text):
        yield "function-name", line(match.start()), match[0]
    regional = set()
    for match in REGIONAL.finditer(text):
        regional.add(line(match.start()))
        yield "raw-address", line(match.start()), match[0]
    for match in HEX_WORD.finditer(text):
        if is_address(int(match[1], 16)) and line(match.start()) not in regional:
            yield "raw-address", line(match.start()), match[0]
    for match in ACCESS.finditer(text):
        if text.rfind("#define", text.rfind("\n", 0, match.start()) + 1, match.start()) >= 0:
            continue
        found = arguments(text, match.end())
        index = OFFSET_ARGUMENT[match.lastindex - 1]
        if len(found) <= index:
            continue
        offset = re.sub(r"\b[A-Z][A-Z0-9_]*\([^()]*\)|\[[^\]]*\]", "", found[index])
        if re.search(r"(?<![\w.])" + NUMBER + r"(?![\w.])", offset):
            yield "literal-offset", line(match.start()), match[0] + ", ".join(found) + ")"
    for match in PLACEHOLDER.finditer(text):
        yield "placeholder", line(match.start()), match[0]


def map_findings(name, text):
    seen = {}
    for match in DEFINITION.finditer(text):
        line = text.count("\n", 0, match.start()) + 1
        if match[2] in seen:
            yield "duplicate", line, f"{match[1]} and {seen[match[2]]}"
        seen[match[2]] = match[1]
        if PLACEHOLDER.fullmatch(match[1]):
            yield "placeholder", line, match[1]


def collect():
    found = []
    for path in sorted(SOURCE.rglob("*")):
        if path.suffix not in (".c", ".h", ".cpp") or path.name in NOT_GAME_CODE:
            continue
        name = path.relative_to(ROOT).as_posix()
        text = path.read_text(encoding="utf-8")
        scan = map_findings if path.name in ADDRESS_MAP else findings_in
        found += [(rule, name, line, item) for rule, line, item in scan(name, text)]
    text = GENERATOR.read_text(encoding="utf-8")
    for match in SEGMENT_NAMED.finditer(text):
        found.append(("function-name", GENERATOR.relative_to(ROOT).as_posix(),
                      text.count("\n", 0, match.start()) + 1, match[1]))
    return found


def load_exceptions():
    if not EXCEPTIONS.exists():
        return []
    entries = tomllib.loads(EXCEPTIONS.read_text(encoding="utf-8")).get("exception", [])
    for entry in entries:
        if entry.get("rule") not in RULES or not entry.get("name") or not entry.get("reason", "").strip():
            sys.exit(f"{EXCEPTIONS.name}: every exception needs a known rule, a name and a reason: {entry}")
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--summary", action="store_true", help="count findings by rule and file")
    parser.add_argument("files", nargs="*", help="report only these files")
    options = parser.parse_args()
    exceptions = load_exceptions()
    used = set()
    remaining = []
    for rule, name, line, item in collect():
        for index, entry in enumerate(exceptions):
            if entry["rule"] == rule and entry["name"] == " ".join(item.split()) and entry.get("file", name) == name:
                used.add(index)
                break
        else:
            remaining.append((rule, name, line, item))
    if options.files:
        remaining = [entry for entry in remaining if any(entry[1].endswith(name) for name in options.files)]
    if options.summary:
        for (rule, name), count in sorted(collections.Counter(entry[:2] for entry in remaining).items()):
            print(f"{count:5} {rule:15} {name}")
    else:
        for rule, name, line, item in remaining:
            print(f"{name}:{line}: {rule}: {' '.join(item.split())}")
    stale = [entry for index, entry in enumerate(exceptions) if index not in used]
    if not options.files:
        for entry in stale:
            print(f"{EXCEPTIONS.name}: unused exception: {entry['rule']} {entry['name']}")
    totals = collections.Counter(entry[0] for entry in remaining)
    print("; ".join(f"{rule} {totals[rule]}" for rule in RULES) + f"; exceptions {len(used)}")
    return 1 if remaining or (stale and not options.files) else 0


if __name__ == "__main__":
    sys.exit(main())
