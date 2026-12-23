# Decompilation approach

Status: **Active direction**. The long-term target is complete, preservation-quality
decompilation. The current replacements are complete behavioral reconstructions,
not byte-matching builds of the original source.

This page has two parts. The first is the project-neutral approach shared with
other static-recompilation ports. The second records how AeroGauge Recompiled
applies it. The current generated report is the
[decompilation progress map](decompilation-progress/index.html).

## Why decompile when static recompilation already runs?

Static recompilation answers an execution question: it translates original
machine code into native code. Decompilation answers an ownership question: it
recovers what the program means. The important product is not merely another
way to run the game. It is readable logic, named data, explicit invariants,
and behavior that can be changed safely.

The practical benefits are:

- fewer fixed addresses, register assumptions, stack offsets, and instruction
  hooks;
- safer gameplay, rendering, input, and content enhancements;
- stable mod seams that can be documented without exposing raw memory;
- better debugging because knowledge lives in types, names, tests, and invariants;
- deterministic comparison against the original program instead of repeated
  rediscovery;
- a cleaner preservation record for future ports, regional comparison, and
  research;
- eventually, the option to compile more of the game as ordinary native source
  rather than as machine-translated output.

These benefits arrive incrementally. A project does not need to wait for 100%
coverage before a migrated system becomes easier to maintain.

## What 100% means

Three different measurements must not be conflated:

1. **Coverage:** every original code body, data layout, and asset reference has
   a readable owner.
2. **Assurance:** the reconstruction is verified. Behavioral equivalence is a
   useful intermediate stage. Byte-identical preservation is the stronger final
   evidence for code where the original bytes and build process are known.
3. **Execution architecture:** the game may still run through a static
   recompilation pipeline even after a function is reconstructed. Moving to a
   natively compiled decompilation runtime is a separate migration.

A clean 100% target therefore means more than translating every function once.
It means a coherent source baseline, correct data ownership, a reproducible
preservation check, and a clear separation between retail behavior and port
enhancements. Enhancements should layer on top of that baseline rather than
being hidden inside it.

Data and assets are part of the complete preservation target, but the current
progress report measures declared code entries and code bytes first. A future
report revision should add data coverage only after data ownership is defined
well enough to measure honestly.

## Rules of the approach

1. **Migrate complete behavioral units.** Do not call a convenient block a
   function when the original boundary is unknown. Shared tails and alternate
   entries belong to the same analysis until their relationship is proven.
2. **Evidence precedes names.** Unknown fields remain unnamed. Generated C and
   machine-learning or decompiler output are leads, not proof.
3. **Use an independent oracle.** Compare persistent memory and ordered service
   calls against the original body. The oracle must not reuse the production
   reconstruction as its own evidence.
4. **Preserve original entry behavior.** Entry addresses, indirect callers,
   mod-replacement regeneration, byte order, field widths, units, timing, and failure
   behavior remain compatibility requirements.
5. **Separate retail behavior from enhancements.** A behavior-preserving core
   comes first. Port settings and enhancements enter through explicit,
   documented seams.
6. **Keep host services outside gameplay.** Devices, files, windows, renderer
   backends, Android lifecycle, and frontend policy remain host-owned. Guest
   source owns game rules and game state.
7. **Treat regions as separate until proven.** A matching name or instruction
   sequence does not authorize installing one region's replacement at another
   region's address.
8. **Move settled knowledge into durable form.** The result belongs in source,
   tests, symbol data, and stable documentation rather than only in a pull
   request or investigation note.

## Stages

### Stage 0: inventory and boundaries

Build a trustworthy symbol table, correct split or merged functions, identify
alternate entries, and record static callers. Classify stubs, native runtime
replacements, overlaps, and unclassified bytes. This stage is not optional:
bad boundaries make later percentages meaningless.

### Stage 1: behavioral source ownership

Recover a complete unit in readable source. Preserve unknowns explicitly.
Compile it through the existing port pipeline while that pipeline is still the
production runtime. Verify it against an independent original-body oracle and
run the normal port checks. All current AeroGauge replacements are at this
stage.

### Stage 2: system hardening

Connect recovered functions through recovered data structures rather than
isolated address bindings. Replace private host shortcuts with named guest or
mod capabilities. Retire hooks only when their complete owner is understood.
At this stage, a system becomes maintainable rather than merely translated.

### Stage 3: preservation hardening

Reconstruct original file, data, compiler, assembler, and link behavior well
enough for byte-identical output where that is achievable. Keep enhancements
outside the preservation baseline. A byte-matched body is stronger evidence
than a finite behavioral matrix because the comparison is exhaustive for that
body's bytes.

### Stage 4: native integration

Decide whether the executable still needs machine-translated runtime plumbing.
A complete decompilation can initially continue through that pipeline for
compatibility. Replacing emulated-memory and recompiled-register machinery
with native objects is a separate architectural migration and should not be
pretended to happen automatically at 100% source coverage.

## Measurement contract

The checked-in [decompilation registry](../decompilation.toml) is the source
of truth for complete source replacements. The generated report reads that
registry, the USA symbol table, and the USA recompilation configuration. It
reports:

- **function entries:** complete source-owned entries divided by independent
  declared entries. A replacement can list non-independent split fragments in
  its `absorbs` field; those fragments are excluded from the denominator
  instead of being counted as remaining work;
- **code bytes:** ranges covered by complete source replacements divided by
  declared function ranges. Ranges are unioned within each code section and
  then summed, so overlays that reuse one runtime address remain distinct
  bodies;
- **byte-matched bytes:** the subset with byte-identical preservation evidence;
- **overlapping declarations:** bytes named by more than one entry, reported
  separately rather than counted twice in the headline percentage;
- **mixed-source bytes:** source coverage that also has a non-source
  declaration. These bytes remain visible instead of being silently treated as
  exclusive ownership;
- **unclassified bytes:** bytes inside a code section but outside every
  declared function range.

Function count and byte count answer different questions. A small handler and
a large scene builder each count as one function, but their byte impact differs.
Alternate entries and shared tails can overlap, so summing declared function
sizes is not a valid total. Absorbed split fragments do not compete with their
complete replacement for display area.

A percentage is evidence about declared code only. It is not a claim that data,
assets, regional overlays, or native runtime integration are complete.

## Adding a replacement in this repository

1. Select a complete unit using maintenance impact, feature value, behavior
   risk, and oracle feasibility.
2. Prove its boundaries, incoming edges, outgoing calls, data references,
   widths, units, owner thread, game phase, and failure behavior against each
   supported ROM. USA and Japan Rev A use separate verified addresses; car
   records and ticker registers differ between regions.
3. Add or update its `[[replacement]]` entry in
   [decompilation.toml](../decompilation.toml) with the source file,
   documentation, verification summary, and status. Use `behavioral` until a
   byte-matched preservation check exists; reserve `matching` for that stronger
   state.
4. Implement the complete replacement in `src/` using the N64Recomp memory
   helpers for guest RDRAM. Add one row to `NATIVE_REPLACEMENTS` in
   `scripts/gen_syms_toml.py` with the USA entry, the Japan Rev A entry, and the
   native name, then regenerate both regions. Prove both regions before adding
   the row. Port behavior enters through a function declared in
   `src/aero_port_seams.h`, never through an instruction hook.
5. Add the function to an independent ROM oracle. Most functions belong in
   `tests/test_rom_equivalence.c`, which compares persistent memory, ordered
   calls, and arguments against the original body for both regions. The
   focused `car_lod`, `scene_scissor`, and `race_intro` tests follow the same
   rule with their own fixtures.
6. Run the focused CTest target first, then the normal build and scenario
   checks when the change can affect them.
7. Regenerate and review the progress report:

~~~text
python -B tools/build_decompilation_progress.py
python -B tools/build_decompilation_progress.py --check
python -B -m unittest tests.test_decompilation_progress -v
~~~

The generated report is checked in so a reader can inspect the current map
without Python, a ROM, or a build tree. It contains no ROM bytes.

## Current AeroGauge application

The registry measures the USA symbol table (`aerogauge.syms.toml`) and
recompilation configuration (`aerogauge.us.toml`). Japan Rev A
(`aerogauge.jp.syms.toml` / `aerogauge.jp.toml`) is tracked separately in
`notes` until a per-region registry is warranted.

The current complete behavioral replacements are:

- **car-lod** ([aero_car_lod.c](../src/aero_car_lod.c)):
  `func_80007538` (car visibility and detail selection),
  `func_8005A034` (car model rebuild), and
  `func_8005A2D4` (car part animation). Verified by `car_lod` and `car_lod_jp`
  and documented in the [ROM reference](reference/rom.md).
- **scene-scissor** ([aero_scene_scissor.c](../src/aero_scene_scissor.c)):
  `func_800227E4` (scene viewport, scissor, and background builder). Verified
  by `scene_scissor` and `scene_scissor_jp` and documented in the
  [renderer reference](reference/renderer.md).
- **race-intro** ([aero_race_intro.c](../src/aero_race_intro.c)):
  `func_8000D708` (ticker draw),
  `func_8000D97C` (banner draw), and
  `func_800191FC` (overlay dispatcher). Verified by `race_intro` and
  `race_intro_jp` and noted in [testing](testing.md).
- **scene-driver** ([aero_scene_frame.c](../src/aero_scene_frame.c)):
  `func_80015C8C` (per-frame scene driver).
- **hud-layers** ([aero_hud_layers.c](../src/aero_hud_layers.c)):
  `func_80022408` (2D layer and object dispatcher).
- **race-messages** ([aero_race_messages.c](../src/aero_race_messages.c)):
  `func_8001AB94` (announcement sprite), `func_8001AC64` (wrong way),
  `func_80019508` (race outcome), `func_8001A020` (lap times), and
  `func_8001C030` (championship results).
- **vehicle-input** ([aero_vehicle_input.c](../src/aero_vehicle_input.c)):
  `func_8005C750` and `func_8005C878` (Player 1 and Player 2 input callbacks).
- **car-update** ([aero_car_update.c](../src/aero_car_update.c)):
  `func_80058114` (per-car race update).
- **standings** ([aero_standings.c](../src/aero_standings.c)):
  `func_8001CF48` (race order and rank changes).
- **rcp-schedule** ([aero_rcp_schedule.c](../src/aero_rcp_schedule.c)):
  `func_80065240` (libultra `__scSchedule`).
- **scene-lifecycle** ([aero_scene_lifecycle.c](../src/aero_scene_lifecycle.c)):
  `func_80015D70`, `func_80015F2C`, `func_80015FD0`, `func_80016238`,
  `func_800162C0`, `func_80016B58`, and `func_80016B7C` (race runner, phase
  entry, pause, and setup).
- **vehicle-controls**
  ([aero_vehicle_controls.c](../src/aero_vehicle_controls.c)): `func_80010628`,
  `func_8005C9E4`, `func_8005CB50`, `func_8005CC48`, `func_8005CD40`,
  `func_8005CED4`, `func_8005D04C`, and `func_8005D14C` (control mapper, control
  modes, and gauge publication).
- **render-nodes** ([aero_render_nodes.c](../src/aero_render_nodes.c)):
  `func_80018EA0`, `func_80020EA8`, `func_80021674`, `func_800216E0`,
  `func_800222C0`, `func_800226AC`, `func_80022788`, `func_80022B40`,
  `func_80022C30`, and `func_80022FD0` (render-node matrices, drawing, and layer
  overlays).
- **course-registry** ([aero_course_registry.c](../src/aero_course_registry.c)):
  `func_800062A0`, `func_8000631C`, `func_80007150`, `func_80007310`,
  `func_800077B4`, `func_800078A8`, `func_8000791C`, `func_800204E0`, and
  `func_80020504` (retail course section and object registration).
- **frame-render** ([aero_frame_render.c](../src/aero_frame_render.c)):
  `func_8001E4E0`, `func_8001E540`, `func_8001E8D8`, `func_8001EB1C`,
  `func_8001EC78`, `func_8001F150`, `func_8001F174`, `func_8001F2BC`, and
  `func_8001F2E8` (frame arenas, scene render dispatch, and task packaging).

The units from scene-driver onward are verified by `rom_equivalence_us` and
`rom_equivalence_jp`.

The units below are verified by `rom_differential_us_*` and
`rom_differential_jp_*`. The registry lists every entry address:

- **controller-input** ([aero_controller.c](../src/aero_controller.c)): 11
  functions; controller discovery, pad reading and filtering, player pad
  queries, and Controller Pak startup.
- **guest-math** ([aero_math.c](../src/aero_math.c)): 45 functions;
  trigonometry, random numbers, vectors, and floating-point and fixed-point
  matrices.
- **scene-setup** ([aero_scene_setup.c](../src/aero_scene_setup.c)): 14
  functions; scene, layer, fog, light and camera setup, node transforms, and
  full-screen fills.
- **guest-utility** ([aero_utility.c](../src/aero_utility.c)): 8 functions;
  value easing, strings, bit lookup, and sorting.
- **boot** ([aero_boot.c](../src/aero_boot.c)): 11 functions; boot options,
  thread creation, cartridge reads, and the main message loop.
- **rcp-tasks** ([aero_rcp_tasks.c](../src/aero_rcp_tasks.c)): 4 functions;
  scheduler task queues, task start, yield, and completion.
- **audio-bank** ([aero_audio_bank.c](../src/aero_audio_bank.c)): 6 functions;
  audio heap, sound bank relocation, and sequencer bank selection.
- **audio-sequence** ([aero_audio_sequence.c](../src/aero_audio_sequence.c)):
  10 functions; compact sequence reader and sequence player requests.
- **sound-player** ([aero_sound_player.c](../src/aero_sound_player.c)): 13
  functions; sound effect allocation, requests, and envelope events.
- **synthesizer** ([aero_synthesizer.c](../src/aero_synthesizer.c)): 13
  functions; synthesizer setup, voice lists, and audio command rendering.
- **audio-events** ([aero_audio_events.c](../src/aero_audio_events.c)): 4
  functions; timed audio event queue.
- **voice-control** ([aero_voice_control.c](../src/aero_voice_control.c)): 9
  functions; voice allocation, stealing, and parameter updates.
- **sequence-player**
  ([aero_sequence_player.c](../src/aero_sequence_player.c)): 18 functions; MIDI
  events, notes, channels, and player state.

These are behavioral source reconstructions, not byte-matched preservation.

### Dispatch without hooks

Neither generated configuration contains a `[[patches.hook]]` or
`[[patches.instruction]]` entry, and `tests/test_decompilation_progress.py`
fails if one returns. Each replacement is a named symbol instead:

1. `NATIVE_REPLACEMENTS` gives the entry its source name in the symbol table.
   The recompiler then emits direct calls to that name.
2. The same names go into `[patches] ignored`, so no generated body exists to
   compete with the source, and into `aero_native_replacements`.
3. `scripts/gen_mod_patch_guards.py` turns that second list into an
   address-to-function table. `src/aero_register_overlays.h` merges it into the
   section function table, so indirect callers reach the source function by its
   ROM address. It also marks each entry as protected from mod replacement.

The oracle tests need the original bodies that the shipped build no longer
contains. `tests/generate_rom_reference.py` translates the ROM a second time
with original names and no replacements into `build/rom_reference_us` and
`build/rom_reference_jp`. That output is a test input only and is never linked
into the port.

Other port code in `src/` is intentionally **not** counted in the replacement
percentage:

- **Port seams** such as `aero_hud_widescreen.c`,
  `aero_turbo_boost.c`, `aero_warp.c`, `aero_savestate.c`,
  `aero_cheats_runtime.cpp`, `aero_haptics.cpp`, `aero_full_track.cpp`, and
  `aero_audio_sched.c`
  are enhancements. Recovered functions call them at the points listed in the
  [ROM reference](reference/rom.md#port-seams).
- **Ignored or native runtime entries** (`aero_pak_status`, `aero_pak_read`,
  `aero_pak_write`, and `guPerspectiveF`) are reported separately as
  ignored/native rather than counted as decompiled game source.
- **Transitional guest-memory bridges** (full-course geometry, widescreen HUD
  post-processing, and save-state loading) are documented in
  [architecture](architecture.md#guest-memory-writes-are-transitional) and
  remain targets for cleaner ownership.

High-value future candidates are the callees that the recovered functions
still reach by address: the race-phase body at `0x80002180`, the car update
helpers and track probes, the material table at `0x800217F4`, the texture
generator at `0x800230C8`, the remaining HUD object handlers, and the menu code
that owns the race-launch stores. Recovering those lets the
source functions call each other by name and share recovered structures.
Fixed-address runtime plumbing should not be migrated merely to
raise the percentage; it needs a scheduler, threading, or host-service design
instead.

The target remains 100% decompilation. The route is incremental and evidence
led: recover complete units, prove them independently, harden the data model,
then undertake preservation matching without mixing that baseline with port
enhancements.
