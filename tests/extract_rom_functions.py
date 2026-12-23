"""Extract ROM bodies whose calls all go through the test's function lookup."""
import re
import sys
from pathlib import Path
import tomllib

reference, destination = map(Path, sys.argv[1:3])
addresses = [int(value, 16) for value in sys.argv[3:]]
symbols = tomllib.loads((reference / "reference.syms.toml").read_text(encoding="utf-8"))
functions = symbols["section"][0]["functions"]
names = {function["vram"]: function["name"] for function in functions}
vrams = {function["name"]: function["vram"] for function in functions}
wanted = {names[address]: address for address in addresses}
bodies = {}
for path in (reference / "funcs").glob("*.c"):
    for match in re.finditer(r"RECOMP_FUNC void (\w+)\((.*?)(?=RECOMP_FUNC void |\Z)",
                             path.read_text(encoding="utf-8"), re.S):
        if match[1] in wanted:
            bodies[match[1]] = match[2]
if missing := wanted.keys() - bodies.keys():
    raise SystemExit(f"Missing ROM bodies: {sorted(missing)}")


def through_lookup(match):
    return f"{match[1]}LOOKUP_FUNC(0x{vrams[match[2].removesuffix("_recomp")]:08X}u)(rdram, ctx);"


destination.write_text('#include "recomp.h"\n\n' + "\n".join(
    f"void rom_{address:08X}(" + re.sub(
        r"^( +)(\w+)\(rdram, ctx\);", through_lookup, bodies[name], flags=re.M)
    for name, address in wanted.items()), encoding="utf-8")
