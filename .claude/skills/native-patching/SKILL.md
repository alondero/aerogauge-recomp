---
name: native-patching
description: Make a surgical change to the recompiled game — route a function natively, recover a game function, stub a recompiler error, or patch a submodule (RT64/N64ModernRuntime). Use whenever a fix or enhancement must touch recompilation config, add a native replacement in src/, or change lib/ submodule code.
---

# Surgical patching of the recompilation

There are exactly four mechanisms. Pick the narrowest one that works, and
remember the iron rule: **recompilation, not game design** — translate what the
ROM does; never invent timeouts, seeds, or transition values. A shortcut is
scaffolding: name it as such and pair it with a tracker issue.

## Mechanism 1 — LIBULTRA_NAMES (route an OS function to librecomp/ultramodern)

For libultra functions only. Add `vram: "osName"` to `LIBULTRA_NAMES` in
`scripts/gen_syms_toml.py` **with a byte-evidence comment** (the dict comments
are the authoritative identification record). N64Recomp then renames call sites
`<name>_recomp` and the runtime provides it.

## Mechanism 2 — NATIVE_NAMES (replace a GAME function with a native)

For enhancements that swap a whole function body (e.g. `aero_draw_distance.cpp`
replacing guPerspectiveF). Add to `NATIVE_NAMES` in `gen_syms_toml.py` → emitted
as `[patches] ignored`. N64Recomp skips the body but does NOT rename call
sites, so `src/` must export the bare name, `extern "C"`, with signature
`void name(uint8_t* rdram, recomp_context* ctx)`.

**Guest ABI (o32):** args in `ctx->r4..r7`, further args on the stack via
`MEM_W(0x10 + 4*n, ctx->r29)`; floats arrive as bit patterns in the low 32 bits
of the gpr; return in `ctx->r4`-equivalent v0 (`ctx->r2`). Implicit-decl
warnings in the generated C are expected and harmless.

## Mechanism 3 — NATIVE_REPLACEMENTS (recover a whole game function)

For observing or augmenting game code. **There are no instruction hooks in
either region, and a test fails if one is added.** Recover the complete owning
function instead:

1. Write the behaviour-preserving function in `src/` with the N64Recomp memory
   helpers (`src/aero_guest.h` has the call helpers; `docs/decompilation.md`,
   "Names, addresses, and offsets", says which header holds each name).
2. Call port behaviour from it through a function declared in
   `src/aero_port_seams.h`.
3. Add `(us_entry, jp_entry, "native_name")` to `NATIVE_REPLACEMENTS` in
   `gen_syms_toml.py` and regenerate both regions. Never edit the TOMLs; hand
   edits are dropped on regeneration.
4. Add a case to `tests/test_rom_equivalence.c`, which runs it against the
   original body from `build/rom_reference_{us,jp}`.
5. Add its `[[replacement]]` entry to `decompilation.toml` and rebuild the
   progress report. See `docs/decompilation.md`.

Seam conventions: read the DL cursor via the holder pointer (AeroGauge has no
global cursor; see `docs/reference/rom.md`); gate on scene/phase globals, never
on frame counts; give every behavioural seam an `AERO_*` env kill-switch; read
game state INSIDE the seam (offline RDRAM dumps race the next frame's rebuild).

## Mechanism 4 — patches/*.patch (submodule fixes: RT64, N64ModernRuntime)

For runtime/renderer bugs (e.g. 0012 PI DMA OSIoMesg). Workflow:
1. Edit `lib/rt64` or `lib/N64ModernRuntime` in place; build + verify.
2. Generate the patch with `git diff --no-index` against a pristine snapshot —
   plain `git -C lib/rt64 diff` bundles the already-applied patches' hunks.
3. Number it after the last patch; **apply order matters** (0011 must follow
   0008/0009 — its context contains their lines). Add it to patches/series.json
   with its target platforms. All build paths use the shared applicator, which
   preserves local edits and accepts an already-applied series.
4. If RT64 has duplicated logic, patch every copy (`coversWholeWidth` exists in
   both rt64_projection_processor.cpp and rt64_framebuffer_renderer.cpp).

## Recompiler-error loop (force_stub.txt)

Whole-ROM recompile fails on a function? `force_stub.txt` (one name per line)
stubs it. Only for functions the port never needs (CP0/kernel); if game code
lands here, fix its boundaries instead (see rom-analysis skill).

## THE build-flow gotcha (has silently eaten fixes twice)

`build.ps1` CONSUMES the checked-in `aerogauge.us.toml`; it does NOT run the
generator. After ANY change to gen_syms_toml.py you MUST:

```powershell
python scripts/gen_syms_toml.py     # regenerates aerogauge.{syms,us}.toml (UTF-8!)
# then re-run N64Recomp + rebuild (build.ps1, or on an already-patched tree:
# cmake --build build --target aerogauge_modern)
```

Otherwise the change silently doesn't land. Also: write tomls as UTF-8 — cp1252
em-dashes break N64Recomp's toml parser.

Every mechanism ends with: host test where the logic is pure (see `tests/`,
compile line in each file's header; `#undef NDEBUG` or Release vacuously
passes), then a boot smoke (build-and-verify skill).
