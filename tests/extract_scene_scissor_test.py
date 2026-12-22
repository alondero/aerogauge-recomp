"""Extract the ROM scene scissor builder into build/."""
import re
import sys
from pathlib import Path

source, destination = map(Path, sys.argv[1:3])
name = "jp_func_80023238" if len(sys.argv) > 3 and sys.argv[3] == "jp" else "func_800227E4"
bodies = [match[0] for path in source.glob("*.c") for match in re.finditer(
    rf"RECOMP_FUNC void {name}\(.*?(?=RECOMP_FUNC void |\Z)", path.read_text(encoding="utf-8"), re.S)]
if len(bodies) != 1:
    raise SystemExit("Expected exactly one ROM scene scissor builder")
destination.write_text('#include "recomp.h"\n'
    'void osVirtualToPhysical_recomp(uint8_t*, recomp_context*);\n'
    + bodies[0].replace(name, "rom_" + name), encoding="utf-8")
