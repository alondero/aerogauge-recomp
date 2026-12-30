#!/usr/bin/env python3
"""Generate src/aero_guest_functions.h: the only source file that spells a guest function address.

AERO_ENTRY(name) is the entry of a function that exists in both supported ROMs.
AERO_GUEST_ENTRY(name) is the same entry as a guest pointer.
AERO_ENTRY_US(name) and AERO_ENTRY_JP(name) name one region's entry, for functions
that only one ROM contains or that differ between them.

Names and addresses come from scripts/gen_syms_toml.py and scripts/japan_rev_a.py,
so the header needs no ROM. Usage: python -B scripts/gen_guest_functions.py [--check]
"""

import argparse
import sys
from pathlib import Path

import gen_syms_toml
import japan_rev_a

OUTPUT = Path(__file__).resolve().parent.parent / "src" / "aero_guest_functions.h"

ASSEMBLY_ENTRIES = (
    (0x8006AB10, 0x8006B5A0, "aero_set_interrupt_mask"),
    (0x8006CCD0, 0x8006DDB0, "aero_write_back_data_cache"),
    (0x80070860, 0x80070A40, "aero_disable_interrupts"),
    (0x80070880, 0x80070A60, "aero_restore_interrupts"),
    (0x80070ECC, 0x8007109C, "aero_suspend_running_thread"),
    (0x80071024, 0x800711F4, "aero_dispatch_next_thread"),
    (0x800712F0, 0x80071610, "aero_probe_translation_buffer"),
    (0x80078830, 0x80077030, "aero_set_status_register"),
    (0x80078840, 0x80077040, "aero_get_status_register"),
    (0x80078900, 0x80077180, "aero_invalidate_instruction_cache"),
    (0x80078980, 0x80077200, "aero_map_debug_translation_entry"),
    (0x8007B830, 0x8007B3C0, "aero_set_timer_compare"),
)


def entries(japanese):
    names = {}
    for us, jp, name in gen_syms_toml.NATIVE_REPLACEMENTS + ASSEMBLY_ENTRIES:
        address = jp if japanese else us
        if address != gen_syms_toml.ABSENT:
            names[address] = name
    owner = japan_rev_a if japanese else gen_syms_toml
    names.update(owner.LIBULTRA_NAMES)
    names.update(owner.NATIVE_NAMES)
    if len(set(names.values())) != len(names):
        sys.exit("a function name has two addresses in one region")
    return names


def render():
    lines = [
        "#ifndef AERO_GUEST_FUNCTIONS_H",
        "#define AERO_GUEST_FUNCTIONS_H",
        "",
        '#include "aero_region.h"',
        "",
        "#define AERO_ENTRY(name) AERO_BRANCH(AERO_ENTRY_US(name), AERO_ENTRY_JP(name))",
        "#define AERO_ENTRY_US(name) AERO_US_##name",
        "#define AERO_ENTRY_JP(name) AERO_JP_##name",
        "#define AERO_GUEST_ENTRY(name) ((gpr)(int32_t)AERO_ENTRY(name))",
        "",
    ]
    for japanese, region in ((False, "US"), (True, "JP")):
        lines += [f"#define AERO_{region}_{name} 0x{address:08X}u"
                  for address, name in sorted(entries(japanese).items())]
        lines.append("")
    return "\n".join(lines + ["#endif", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail when the checked-in header is stale")
    arguments = parser.parse_args()
    text = render()
    if arguments.check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding="utf-8") != text:
            sys.exit(f"{OUTPUT.name} is stale: run python -B scripts/gen_guest_functions.py")
        return
    OUTPUT.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
