"""Prepare every original ROM body, with its register interface, for the differential oracle."""
import argparse
import re
import struct
import sys
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
from gen_syms_toml import ABSENT, NATIVE_REPLACEMENTS

TEXT_VRAM, TEXT_ROM = 0x80000400, 0x1000
LITERALS, LITERALS_END = 0x80080000, 0x800A0000
V0, F0, F12, F14 = 2, 32, 44, 46
BODY_FILES = 4
CALLER_SAVED = sum(1 << r for r in (1, 2, 3, *range(4, 16), 24, 25, 31, *range(32, 52)))
SDK_PREFIX = "sdk_"
NATIVE_ENTRY = re.compile(r"^void (\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{", re.M)


def registers(word):
    """Return the register masks an instruction reads and writes."""
    op, rs, rt, rd = word >> 26, word >> 21 & 31, word >> 16 & 31, word >> 11 & 31
    function = word & 63
    use = define = 0
    if op == 0:
        if function in (8, 9, 17, 19):
            use = 1 << rs
        elif function in (12, 13, 15):
            pass
        elif function in (16, 18):
            define = 1 << rd
        elif function in (0, 2, 3) or function >= 56:
            use, define = 1 << rt, 1 << rd
        elif 24 <= function <= 31:
            use = 1 << rs | 1 << rt
        elif function < 48:
            use, define = 1 << rs | 1 << rt, 1 << rd
    elif op in (1, 6, 7, 22, 23):
        use = 1 << rs
    elif op in (4, 5, 20, 21):
        use = 1 << rs | 1 << rt
    elif 8 <= op <= 14 or op in (24, 25):
        use, define = 1 << rs, 1 << rt
    elif op == 15:
        define = 1 << rt
    elif op in (26, 27, 34, 38):
        use, define = 1 << rs | 1 << rt, 1 << rt
    elif 32 <= op <= 39 or op == 55:
        use, define = 1 << rs, 1 << rt
    elif 40 <= op <= 46 or op == 63:
        use = 1 << rs | 1 << rt
    elif op in (49, 53):
        use, define = 1 << rs, 1 << 32 + rt
    elif op in (57, 61):
        use = 1 << rs | 1 << 32 + rt
    elif op == 17:
        if rs in (0, 1, 2):
            define, use = 1 << rt, 1 << 32 + rd
        elif rs in (4, 5, 6):
            use, define = 1 << rt, 1 << 32 + rd
        elif rs >= 16:
            use = 1 << 32 + rd
            if function <= 3 or function >= 48:
                use |= 1 << 32 + rt
            if function < 48:
                define = 1 << 32 + (word >> 6 & 31)
    return use & ~1, define & ~1


class Body:
    def __init__(self, vram, words):
        self.vram, self.words = vram, words
        count = len(words)
        self.frame = next((0x10000 - (w & 0xFFFF) for w in words[:12] if w >> 16 == 0x27BD and w & 0x8000), 0)
        loads = {w & 0xFFFF for w in words if w >> 26 in (32, 33, 35, 36, 37, 49, 53) and w >> 21 & 31 == 29}
        self.stack_words = 0
        self.masks, self.next, self.calls, self.exits = [], [[] for _ in words], {}, set()
        for word in words:
            use, define = registers(word)
            if word >> 26 == 43 and word >> 21 & 31 == 29 and 4 <= (word >> 16 & 31) <= 7:
                slot = self.frame + 4 * ((word >> 16 & 31) - 4)
                if word & 0xFFFF == slot and not loads & {slot, slot + 1, slot + 2, slot + 3}:
                    use = 1 << 29
            self.masks.append((use, define))
        for offset in loads:
            if self.frame + 0x10 <= offset < self.frame + 0x60:
                self.stack_words = max(self.stack_words, (offset - self.frame - 0x10) // 4 + 1)
        after_jump = [i + 2 for i, w in enumerate(words) if i + 2 < count and self.unconditional(w)]
        delayed = set()
        for i, word in enumerate(words):
            if i in delayed:
                continue
            op, function = word >> 26, word & 63
            target = None
            if op in (1, 4, 5, 6, 7, 20, 21, 22, 23) or (op == 17 and word >> 21 & 31 == 8):
                offset = (word & 0xFFFF) - (word & 0x8000) * 2
                target = i + 1 + offset
            elif op == 2:
                target = ((0x80000000 | (word & 0x3FFFFFF) << 2) - vram) // 4
            jump = op in (2, 3) or (op == 0 and function in (8, 9))
            if target is None and not jump:
                if i + 1 < count:
                    self.next[i].append(i + 1)
                continue
            if i + 1 >= count:
                self.exits.add(i)
                continue
            delayed.add(i + 1)
            self.next[i].append(i + 1)
            follow = self.next[i + 1]
            likely = op in (20, 21, 22, 23) or (op == 17 and word >> 17 & 1) or (op == 1 and (word >> 16 & 3) > 1)
            if op == 3 or (op == 0 and function == 9):
                self.calls[i + 1] = 0x80000000 | (word & 0x3FFFFFF) << 2 if op == 3 else None
                if i + 2 < count:
                    follow.append(i + 2)
            elif op == 0:
                if word >> 21 & 31 == 31:
                    self.exits.add(i + 1)
                else:
                    follow.extend(after_jump)
            else:
                if 0 <= target < count:
                    follow.append(target)
                else:
                    self.exits.add(i + 1)
                if not self.unconditional(word) and i + 2 < count:
                    (self.next[i] if likely else follow).append(i + 2)

    @staticmethod
    def unconditional(word):
        return word >> 16 == 0x1000 or word >> 26 == 2 or (word >> 26 == 0 and word & 63 == 8)

    def solve(self, arguments, returns):
        live = [0] * len(self.words)
        self.after_call = {}
        returned = returns.get(self.vram, 0)
        changed = True
        while changed:
            changed = False
            for i in range(len(self.words) - 1, -1, -1):
                out = returned if i in self.exits else 0
                for j in self.next[i]:
                    out |= live[j]
                if i in self.calls:
                    self.after_call[i] = out
                    out = out & ~CALLER_SAVED | arguments.get(self.calls[i], 0)
                use, define = self.masks[i]
                value = out & ~define | use
                if value != live[i]:
                    live[i], changed = value, True
        return live[0] if live else 0


def interfaces(bodies):
    """Solve argument and result registers across the whole call graph."""
    argument_mask = 0xF0 | 1 << F12 | 1 << F14
    result_mask = 1 << V0 | 1 << F0
    arguments, returns, callers = {}, {}, {}
    for body in bodies.values():
        for callee in body.calls.values():
            callers.setdefault(callee, set()).add(body.vram)
    pending = set(bodies)
    while pending:
        vram = pending.pop()
        body = bodies[vram]
        needed = body.solve(arguments, returns) & argument_mask
        if needed != arguments.get(vram, 0):
            arguments[vram] = needed
            pending |= callers.get(vram, set())
        for index, callee in body.calls.items():
            result = body.after_call[index] & result_mask
            if callee in bodies and result & ~returns.get(callee, 0):
                returns[callee] = returns.get(callee, 0) | result
                pending.add(callee)
    return arguments, returns


def constants(words):
    values = set()
    for word in words:
        op, immediate = word >> 26, word & 0xFFFF
        if op in (8, 9, 10, 11) and word >> 21 & 31 != 29:
            values |= {immediate - (immediate & 0x8000) * 2}
        elif op in (12, 13, 14):
            values.add(immediate)
        elif op == 15 and not 0x8000 <= immediate < 0x8040:
            values.add((immediate << 16) - (immediate >> 15 << 32))
    return sorted(values)[:64]


def skips_delay_slot(word):
    """Report whether a branch runs its delay slot only when taken."""
    op, rs, rt = word >> 26, word >> 21 & 31, word >> 16 & 31
    return 20 <= op <= 23 or (op == 1 and rt & 2 != 0) or (op == 17 and rs == 8 and rt & 2 != 0)


def branch_target(index, word):
    """Return the word index a conditional or short unconditional branch may continue at."""
    op = word >> 26
    if op in (1, 4, 5, 6, 7, 20, 21, 22, 23) or (op == 17 and word >> 21 & 31 == 8):
        return index + 1 + (word & 0xFFFF) - (word & 0x8000) * 2
    return None


def shared_values(states):
    """Merge the constants of several paths, dropping registers that hold different ones."""
    merged = {}
    for state in states:
        for register, value in state.items():
            merged.setdefault(register, set()).add(value)
    return {register: values.pop() for register, values in merged.items() if len(values) == 1}


def literal_pool(bodies):
    """Find float words loaded from fixed addresses that no instruction stores."""
    loaded, stored = set(), set()
    for body in bodies.values():
        known, incoming, slot_of, at_table_jump = {}, {}, None, {}
        for i, word in enumerate(body.words):
            if i in incoming:
                states = incoming.pop(i)
                known = shared_values(states if known is None else [known, *states])
            known = at_table_jump if known is None else known
            op, rs, rt, immediate = word >> 26, word >> 21 & 31, word >> 16 & 31, word & 0xFFFF
            signed = immediate - (immediate & 0x8000) * 2
            known, before = dict(known), known
            if op in (49, 53, 57, 61, 40, 41, 43) and rs in known:
                address = known[rs] + signed & 0xFFFFFFFF
                target = loaded if op in (49, 53) else stored
                target |= {address & ~3, address + 4 & ~3} if op in (53, 61) else {address & ~3}
            if op == 15:
                known[rt] = immediate << 16
            elif op == 9 and rs in known:
                known[rt] = known[rs] + signed & 0xFFFFFFFF
            else:
                for register in range(1, 32):
                    if registers(word)[1] >> register & 1:
                        known.pop(register, None)
            if slot_of is not None:
                target = branch_target(i - 1, slot_of)
                if target is not None and target > i:
                    incoming.setdefault(target, []).append(dict(known))
                if Body.unconditional(slot_of):
                    if slot_of >> 26 == 0 and slot_of >> 21 & 31 != 31:
                        at_table_jump = dict(known)
                    known = None
                elif skips_delay_slot(slot_of):
                    known = before
                slot_of = None
            elif branch_target(i, word) is not None or Body.unconditional(word):
                slot_of = word
    return sorted(address for address in loaded - stored if LITERALS <= address < LITERALS_END)


def mark_blocks(text):
    """Turn the address comment that begins each basic block into a coverage mark."""
    lines, blocks, pending = [], [], False
    for line in text.splitlines():
        comment = re.match(r"^ +// 0x([0-9A-F]{8}): ", line)
        if comment is None:
            if re.match(r"^    (goto \w+|return);", line):
                pending = False
            pending = pending or line == "    }" or re.match(r"^(RECOMP_FUNC |L_\w+:|    skip_\d+:)", line) is not None
            lines.append(line)
        elif pending:
            blocks.append(int(comment[1], 16))
            lines.append(f"    DIFFERENTIAL_BLOCK(0x{comment[1]}u);")
            pending = False
    return "\n".join(lines) + "\n", blocks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("replacements", type=Path, help="generated recompiler symbol table")
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    args = parser.parse_args()
    rom = args.rom.read_bytes()
    section, = tomllib.loads((args.reference / "reference.syms.toml").read_text(encoding="utf-8"))["section"]
    replaced, = tomllib.loads(args.replacements.read_text(encoding="utf-8"))["section"]
    bodies = {}
    names = {}
    for function in section["functions"]:
        offset = function["vram"] - TEXT_VRAM + TEXT_ROM
        words = struct.unpack_from(f'>{function["size"] // 4}I', rom, offset)
        bodies[function["vram"]] = Body(function["vram"], words)
        names[function["vram"]] = function["name"]
    arguments, returns = interfaces(bodies)
    pool = literal_pool(bodies)
    entries = {name for path in args.sources for name in NATIVE_ENTRY.findall(path.read_text(encoding="utf-8"))}
    natives = {}
    for function in replaced["functions"]:
        for name in (function["name"], SDK_PREFIX + function["name"]):
            if name in entries:
                natives[function["vram"]] = name
    single_region = {name for us, jp, name in NATIVE_REPLACEMENTS if ABSENT in (us, jp)}
    if missing := sorted(entries - set(natives.values()) - single_region):
        raise SystemExit("Entries absent from the symbol table: " + ", ".join(missing))

    args.output.mkdir(parents=True, exist_ok=True)
    defined, blocks = set(), []
    start = re.compile(r"^RECOMP_FUNC void (\w+)\(", re.M)
    for old in args.output.glob("*.c"):
        old.unlink()
    for path in sorted((args.reference / "funcs").glob("*.c")):
        text = path.read_text(encoding="utf-8")
        found = start.findall(text)
        if not found:
            continue
        defined |= set(found)
        text, marked = mark_blocks(text)
        blocks += marked
        text = start.sub(r"RECOMP_FUNC void rom_\1(", text)
        declarations = "".join(f"void rom_{n}(uint8_t*, recomp_context*);\n" for n in found)
        text = text.replace('#include "funcs.h"\n', '#include "funcs.h"\n' + declarations)
        (args.output / path.name).write_text(text, encoding="utf-8")

    for part in range(BODY_FILES):
        included = sorted(args.output.glob("funcs_*.c"))[part::BODY_FILES]
        (args.output / f"bodies_{part}.c").write_text(
            "".join(f'#include "{path.name}"\n' for path in included), encoding="utf-8")

    called = set()
    for path in (args.reference / "funcs").glob("*.c"):
        called |= set(re.findall(r"^ +(\w+)\(rdram, ctx\);", path.read_text(encoding="utf-8"), re.M))
    lines = ['#include "differential.h"', ""]
    rows = []
    for vram, name in names.items():
        recompiled = name in defined
        symbol = name if recompiled or name in called else name + "_recomp"
        argument, result = arguments.get(vram, 0), returns.get(vram, 0)
        flags = (argument >> 4 & 15) | (argument >> F12 & 1) << 4 | (argument >> F14 & 1) << 5 | \
            (result >> V0 & 1) << 6 | (result >> F0 & 1) << 7
        body = "NULL"
        if recompiled:
            lines.append(f"void rom_{name}(uint8_t*, recomp_context*);")
            body = f"rom_{name}"
        native = "NULL"
        if vram in natives:
            native = natives[vram]
            lines.append(f"void {native}(uint8_t*, recomp_context*);")
            literals = constants(bodies[vram].words)
            body_end = vram + 4 * len(bodies[vram].words)
            marks = sorted({a for a in blocks if vram <= a < body_end})
            lines.append(f"static const uint32_t k_blocks_{vram:08X}[] = {{{', '.join(f'0x{a:08X}u' for a in marks)}}};")
            lines.append(f"static const int32_t k_literals_{vram:08X}[] = {{{', '.join(map(str, literals)) or 0}}};")
        literal = "NULL, 0, NULL, 0"
        if vram in natives:
            literal = f"k_literals_{vram:08X}, {max(len(literals), 1)}, k_blocks_{vram:08X}, {len(marks)}"
        index = len(rows)
        lines.append(f"void {symbol}(uint8_t* rdram, recomp_context* ctx) {{ differential_call(rdram, ctx, {index}); }}")
        if vram in natives and natives[vram].startswith(SDK_PREFIX):
            alias = natives[vram].removeprefix(SDK_PREFIX) + "_recomp"
            lines.append(f"void {alias}(uint8_t* rdram, recomp_context* ctx) {{ differential_call(rdram, ctx, {index}); }}")
        rows.append(f'    {{0x{vram:08X}u, "{natives.get(vram, name)}", {symbol}, {body}, {native}, 0x{flags:X}, '
                    f"{bodies[vram].stack_words}, {len(bodies[vram].words)}, {literal}}},")
    known = {names[v] if names[v] in defined or names[v] in called else names[v] + "_recomp" for v in names}
    if unknown := sorted(called - known):
        raise SystemExit("Calls without a declared body: " + ", ".join(unknown))
    lines += ["", "const DifferentialFunction k_functions[] = {", *rows, "};",
              f"const unsigned k_function_count = {len(rows)};",
              f"const uint32_t k_float_literals[] = {{{', '.join(f'0x{a:08X}u' for a in pool)}}};",
              f"const unsigned k_float_literal_count = {len(pool)};", ""]
    (args.output / "table.c").write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
