"""Extract the ROM car LOD bodies and the routines they call."""
import re
import sys
from pathlib import Path

source, destination = map(Path, sys.argv[1:3])
japanese = len(sys.argv) > 3 and sys.argv[3] == "jp"
functions = {}
for path in source.glob("*.c"):
    for match in re.finditer(r"RECOMP_FUNC void (\w+)\(.*?(?=RECOMP_FUNC void |\Z)",
                             path.read_text(encoding="utf-8"), re.S):
        functions[match[1]] = match[0]
roots = (["jp_func_80007980", "jp_func_8005A38C", "jp_func_8005A660"] if japanese
         else ["func_80007538", "func_8005A034", "func_8005A2D4"])
root_pattern = re.compile(r"\b(" + "|".join(roots) + r")\b")
references = [root_pattern.sub(r"rom_\1", functions[name]) for name in roots]

pending = [callee for name in roots for callee in re.findall(r"\b(\w+)\(rdram, ctx\);", functions[name])]
seen = set()
while pending:
    name = pending.pop()
    if name in seen or name in roots:
        continue
    seen.add(name)
    pending.extend(re.findall(r"\b(\w+)\(rdram, ctx\);", functions[name]))
declared = sorted(seen | {"rom_" + name for name in roots})
destination.write_text('#include "recomp.h"\n' +
    "\n".join(f"void {name}(uint8_t*, recomp_context*);" for name in declared) + "\n" +
    "\n".join(functions[name] for name in sorted(seen)) + "\n" +
    "\n".join(references), encoding="utf-8")
