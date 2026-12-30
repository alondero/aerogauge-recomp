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
  declared entries that are not handwritten assembly. A replacement can list non-independent split fragments in
  its `absorbs` field; those fragments are excluded from the denominator
  instead of being counted as remaining work;
- **code bytes:** ranges covered by complete source replacements divided by
  declared function ranges. Ranges are unioned within each code section and
  then summed, so overlays that reuse one runtime address remain distinct
  bodies;
- **runtime entries:** recovered source for library functions that the port
  does not execute, because N64ModernRuntime or host code provides them. They
  count as recovered source and are listed with their own status;
- **handwritten assembly:** original assembly with no C form. It is listed with
  the reason and left out of both denominators instead of being counted as
  recovered;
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
   state. Use `runtime` for a library function whose recovered source is only
   compared with the ROM because the host runtime executes in its place.
4. Implement the complete replacement in `src/` using the N64Recomp memory
   helpers for guest RDRAM. Add one row to `NATIVE_REPLACEMENTS` in
   `scripts/gen_syms_toml.py` with the USA entry, the Japan Rev A entry, and the
   native name, then regenerate both regions. Prove both regions before adding
   the row. Use `ABSENT` for the region that has no such function. Port
   behavior enters through a function declared in
   `src/aero_port_seams.h`, never through an instruction hook. Write it with the
   shared names described under [Names, addresses, and
   offsets](#names-addresses-and-offsets).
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

## Names, addresses, and offsets

Game code in `src/` says what it touches, not where it is. To change a system,
start from these headers. A name found there works in both regions.

| To find or add | Look in |
| --- | --- |
| A game function to call or compare with: `AERO_ENTRY(name)` | `src/aero_guest_functions.h`, generated from `scripts/gen_syms_toml.py` |
| A game variable or table | `src/aero_guest_globals.h` |
| A picture, palette, font, or model | `src/aero_guest_assets.h` |
| Scenes, race phases and modes, race setup and race state fields | `src/aero_race_layout.h` |
| Car, waypoint, course table, and craft settings fields | `src/aero_car_layout.h` |
| Render node, layer, light, fog, and render state fields | `src/aero_render_layout.h` |
| Display-list commands | `src/aero_display_list.h`, `src/aero_menu_sprite.h` |
| Championship, course record, and save data fields | `src/aero_championship_layout.h`, `src/aero_course_record_layout.h`, `src/aero_save_layout.h` |
| Controller Pak notes and ghosts | `src/aero_pak_layout.h`, `src/aero_ghost_layout.h` |
| Title and attract sequence, and sprites | `src/aero_sequence_layout.h`, `src/aero_sprite_layout.h` |
| Songs, sound effects, and sound library records | `src/aero_sound_numbers.h`, `src/aero_libaudio.h` |
| N64 system library records | `src/sdk/sdk_kernel.h` |

A field used by one file only is an enumerator in that file. The game's address
is written once, in the first three headers. Everything else uses the name:

~~~c
MEM_B(SETUP_COURSE, RACE_SETUP) = course;
aero_guest_call(rdram, ctx, AERO_ENTRY(aero_order_race_results), table, 0, 0, 0);
~~~

`scripts/check_readability.py` runs in CI and rejects:

- a function named after its address;
- a guest address outside the three address headers;
- a guest memory access whose offset is a number, zero included (use
  `GLOBAL_W(name)` for a variable and `POINTEE_W(pointer)` for a pointer);
- a name that only restates an offset, such as `SETUP_FIELD_0A`; and
- two names for one address in the same region. `NAME_PAIR` and `NAME_ADDRESS`
  are other forms of `NAME`, for tables that hold both regions' addresses.

Never guess a name to satisfy the check. A wrong name is worse than a number,
because the next reader will trust it. Base a name on every reader and writer
(`tools/rom/find_refs.py`), on the decoded picture or text, or on a documented
library structure. If the evidence does not settle the meaning, keep a name such
as `SETUP_FIELD_0A` and add an entry to
`scripts/readability_exceptions.toml` that says what is known and what is
missing. When you learn the meaning, rename it and delete the entry. The check
also fails for an entry that no longer matches anything.

After adding, renaming, or removing a native function, regenerate the function
header:

~~~text
python -B scripts/gen_guest_functions.py
python -B scripts/check_readability.py
~~~

Recovered code keeps the original game's bugs. Record a new one in
[issue 195](https://github.com/alondero/aerogauge-recomp/issues/195) instead of
correcting it as part of another change.

## Current AeroGauge application

The registry measures the USA symbol table (`aerogauge.syms.toml`) and
recompilation configuration (`aerogauge.us.toml`). Japan Rev A
(`aerogauge.jp.syms.toml` / `aerogauge.jp.toml`) is tracked separately in
`notes` until a per-region registry is warranted.

Every USA entry and every Japan Rev A entry is either recovered source or one
of 16 handwritten assembly entries. That is coverage, not byte matching: no
entry has byte-identical evidence, and data ownership is not measured.

### Library functions the port does not execute

[src/sdk](../src/sdk) holds recovered source for 47 functions that the port
replaces with host code: libultra messages, threads, video, audio, cartridge,
RSP and RDP tasks, controllers, EEPROM, and rumble, plus Controller Pak block
access and `guPerspectiveF`. Each entry is named `sdk_` followed by its symbol.
Only the differential test compiles these files. Their addresses are not in
`NATIVE_REPLACEMENTS`, and the port keeps using N64ModernRuntime,
[aero_pak.cpp](../src/aero_pak.cpp), and
[aero_draw_distance.cpp](../src/aero_draw_distance.cpp).

### Handwritten assembly

The `[[assembly]]` entries set or read processor control registers, issue cache
or translation-buffer instructions, or save and load thread registers around an
exception. The host runtime owns those services. The declared range at
`0x80070880` also contains the exception handler, which is why it is the
largest of them.

### Replacements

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
- **guest-math** ([aero_math.c](../src/aero_math.c)): 47 functions;
  trigonometry, random numbers, vectors, and floating-point and fixed-point
  matrices.
- **scene-setup** ([aero_scene_setup.c](../src/aero_scene_setup.c)): 14
  functions; scene, layer, fog, light and camera setup, node transforms, and
  full-screen fills.
- **guest-utility** ([aero_utility.c](../src/aero_utility.c)): 13 functions;
  value easing, strings, bit lookup, and sorting.
- **boot** ([aero_boot.c](../src/aero_boot.c)): 13 functions; boot options,
  thread creation, cartridge reads, and the main message loop.
- **rcp-tasks** ([aero_rcp_tasks.c](../src/aero_rcp_tasks.c)): 4 functions;
  scheduler task queues, task start, yield, and completion.
- **audio-bank** ([aero_audio_bank.c](../src/aero_audio_bank.c)): 8 functions;
  audio heap, sound bank relocation, and sequencer bank selection.
- **audio-sequence** ([aero_audio_sequence.c](../src/aero_audio_sequence.c)):
  16 functions; compact sequence reader and sequence player requests.
- **sound-player** ([aero_sound_player.c](../src/aero_sound_player.c)): 15
  functions; sound effect allocation, requests, and envelope events.
- **synthesizer** ([aero_synthesizer.c](../src/aero_synthesizer.c)): 13
  functions; synthesizer setup, voice lists, and audio command rendering.
- **audio-events** ([aero_audio_events.c](../src/aero_audio_events.c)): 5
  functions; timed audio event queue.
- **voice-control** ([aero_voice_control.c](../src/aero_voice_control.c)): 13
  functions; voice allocation, stealing, and parameter updates.
- **sequence-player**
  ([aero_sequence_player.c](../src/aero_sequence_player.c)): 19 functions; MIDI
  events, notes, channels, and player state.
- **audio-filters** ([aero_audio_filters.c](../src/aero_audio_filters.c)): 26
  functions; voice decoding, resampling, envelopes, and mix buses.
- **audio-reverb** ([aero_audio_reverb.c](../src/aero_audio_reverb.c)): 11
  functions; reverb and chorus delays.
- **midi-sequence** ([aero_midi_sequence.c](../src/aero_midi_sequence.c)): 12
  functions; MIDI sequence reading and markers.
- **runtime-library**
  ([aero_runtime_library.c](../src/aero_runtime_library.c)): 23 functions;
  memory, text, and 64-bit arithmetic helpers.
- **serial-access** ([aero_serial_access.c](../src/aero_serial_access.c)): 4
  functions; exclusive access to controller hardware.
- **audio-players** ([aero_audio_players.c](../src/aero_audio_players.c)): 18
  functions; audio start-up, music and effect slots, oscillators and volume
  fades.
- **audio-manager** ([aero_audio_manager.c](../src/aero_audio_manager.c)): 7
  functions; audio thread, frame building, rsp audio tasks and the sample dma
  cache.
- **audio-sequencer**
  ([aero_audio_sequencer.c](../src/aero_audio_sequencer.c)): 9 functions;
  sequence player events, midi messages, tempo changes and voice panning.
- **race-sounds** ([aero_race_sounds.c](../src/aero_race_sounds.c)): 9
  functions; race sound director, engine, contact, boost, ambience and tunnel
  echo sounds.
- **camera-motion** ([aero_camera_motion.c](../src/aero_camera_motion.c)): 19
  functions; race camera records, grid introductions, follow cameras and debug
  cameras.
- **course-scenery** ([aero_course_scenery.c](../src/aero_course_scenery.c)): 7
  functions; sky and course node lists, camera waypoints and bikini island
  lights.
- **title-screens** ([aero_title_screens.c](../src/aero_title_screens.c)): 11
  functions; boot logos, title screen, mode menu, and controller pak prompts.
- **results-screen** ([aero_results_screen.c](../src/aero_results_screen.c)):
  12 functions; results page layout, input, transitions, and scene exits.
- **results-panels** ([aero_results_panels.c](../src/aero_results_panels.c)):
  20 functions; results backdrops, race times, craft models, and place panels.
- **results-table** ([aero_results_table.c](../src/aero_results_table.c)): 5
  functions; sliding championship standings table.
- **championship** ([aero_championship.c](../src/aero_championship.c)): 4
  functions; finish order, time estimates, rival choice, and championship
  scoring.
- **course-animation**
  ([aero_course_animation.c](../src/aero_course_animation.c)): 63 functions;
  per-frame animators for course objects: spin, sway, billboards, flashing and
  colour cycles.
- **course-surfaces**
  ([aero_course_surfaces.c](../src/aero_course_surfaces.c)): 5 functions;
  surface plane construction, plane projection and edge tests.
- **finish-camera** ([aero_finish_camera.c](../src/aero_finish_camera.c)): 9
  functions; finish and trackside camera selection and movement.
- **attract** ([aero_attract.c](../src/aero_attract.c)): 25 functions; attract
  sequence steps, showcase craft drawing and sprite display lists.
- **credits** ([aero_credits.c](../src/aero_credits.c)): 2 functions; credits
  scroll state and text drawing.
- **race-hud** ([aero_race_hud.c](../src/aero_race_hud.c)): 20 functions; race
  hud records, speed and lap displays, and minimap markers.
- **tuning** ([aero_tuning.c](../src/aero_tuning.c)): 11 functions; game random
  numbers and button-driven tuning helpers.
- **car-effects** ([aero_car_effects.c](../src/aero_car_effects.c)): 30
  functions; car shadow, exhaust, repair, spark, water spray and damage
  effects.
- **text-format** ([aero_text_format.c](../src/aero_text_format.c)): 9
  functions; printf-style text formatting: field parsing, integers, floating
  point and padding.
- **impact-effects** ([aero_impact_effects.c](../src/aero_impact_effects.c)): 7
  functions; wreck sprites, impact flash, flames and sparks, and their scene
  nodes.
- **cpu-driver** ([aero_cpu_driver.c](../src/aero_cpu_driver.c)): 12 functions;
  computer driver control, racing line steering, demo cars and rivals.
- **race-flow** ([aero_race_flow.c](../src/aero_race_flow.c)): 11 functions;
  race phases, countdown, outcomes, pause menu input, exit and race audio.
- **race-timing** ([aero_race_timing.c](../src/aero_race_timing.c)): 11
  functions; frame time, race clock, laps, best laps, finish handling and
  per-car race updates.
- **race-results** ([aero_race_results.c](../src/aero_race_results.c)): 5
  functions; race result records, championship rows and standings publication.
- **race-setup** ([aero_race_setup.c](../src/aero_race_setup.c)): 6 functions;
  race rules, ghosts, car creation, gate tables and course songs.
- **race-views** ([aero_race_views.c](../src/aero_race_views.c)): 14 functions;
  player cameras, camera cycling, player panels and panel markers.
- **model-drawing** ([aero_model_drawing.c](../src/aero_model_drawing.c)): 5
  functions; sprite and node texture loading, material render modes and the car
  model display list.
- **hud-panels** ([aero_hud_panels.c](../src/aero_hud_panels.c)): 10 functions;
  race hud panels: clock, minimap, sprites, damage gauge, rank, view selector
  and temperature gauge.
- **hud-text** ([aero_hud_text.c](../src/aero_hud_text.c)): 12 functions; text
  cursor state and drawing, pause menu, round results and championship points
  pages.
- **scene-lifecycle**
  ([aero_scene_lifecycle.c](../src/aero_scene_lifecycle.c)): 10 functions; race
  setup reset, scene state reset and course overlay loading.
- **frame-render** ([aero_frame_render.c](../src/aero_frame_render.c)): 19
  functions; frame drain, framebuffer addresses, split clear, scene draw
  entries and view projection.
- **usa-captions** ([aero_usa_captions.c](../src/aero_usa_captions.c)): 5
  functions; USA-only course caption, safe championship position, and demo
  position display.
- **controller-pak** ([aero_controller_pak.c](../src/aero_controller_pak.c)): 5
  functions; USA-only save note search and free space checks before the title
  screen.
- **record-page** ([aero_record_page.c](../src/aero_record_page.c)): 7
  functions; course record insertion, lap and race time table, and name entry
  title.
- **versus-results** ([aero_versus_results.c](../src/aero_versus_results.c)): 8
  functions; two-player results layout, times, and outcome labels.
- **options-screen** ([aero_options_screen.c](../src/aero_options_screen.c)):
  21 functions; options input, sound and music previews, volume sliders, and
  drawing.
- **craft-page** ([aero_craft_page.c](../src/aero_craft_page.c)): 12 functions;
  race setup menu dispatch and craft selection layout, carousel, and model
  view.
- **serial-packets** ([aero_serial_packets.c](../src/aero_serial_packets.c)):
  16 functions; controller, EEPROM, and Controller Pak command packets,
  replies, and checksums.
- **kernel-support** ([aero_kernel_support.c](../src/aero_kernel_support.c)):
  19 functions; thread queues, interrupt mask, timer list, cartridge lock, task
  addresses, and overlap-safe copy.
- **pak-files** ([aero_pak_files.c](../src/aero_pak_files.c)): 25 functions;
  Controller Pak identity, page index, note directory, transfer, creation,
  deletion, and repair.
- **device-registers**
  ([aero_device_registers.c](../src/aero_device_registers.c)): 15 functions;
  audio, video, graphics, serial and signal processor register access, serial
  transfers, video state setup, retrace updates and the video manager thread.
- **cartridge-devices**
  ([aero_cartridge_devices.c](../src/aero_cartridge_devices.c)): 11 functions;
  cartridge and disk bus timing, word access, transfers, device registration,
  the disk interrupt handler and the cartridge manager thread.
- **craft-select** ([aero_craft_select.c](../src/aero_craft_select.c)): 8
  functions; single-player craft selection and race launch.
- **versus-select** ([aero_versus_select.c](../src/aero_versus_select.c)): 17
  functions; two-player craft selection screen.
- **course-select** ([aero_course_select.c](../src/aero_course_select.c)): 14
  functions; course selection and controller pak check.
- **menu-footer** ([aero_menu_footer.c](../src/aero_menu_footer.c)): 2
  functions; menu footer bar and mode badge.
- **menu-borders** ([aero_menu_borders.c](../src/aero_menu_borders.c)): 4
  functions; shared menu border, rail and palette pictures.
- **course-records** ([aero_course_records.c](../src/aero_course_records.c)): 4
  functions; course record screen state and input.
- **course-records-drawing**
  ([aero_course_records_drawing.c](../src/aero_course_records_drawing.c)): 12
  functions; course record screen drawing.
- **ghost-save** ([aero_ghost_save.c](../src/aero_ghost_save.c)): 4 functions;
  ghost save page state, controller pak steps and input.
- **ghost-save-drawing**
  ([aero_ghost_save_drawing.c](../src/aero_ghost_save_drawing.c)): 7 functions;
  ghost save page drawing.
- **trial-menu** ([aero_trial_menu.c](../src/aero_trial_menu.c)): 4 functions;
  menu shown after a time trial.
- **options-menu** ([aero_options_menu.c](../src/aero_options_menu.c)): 4
  functions; options menu and record formatting.
- **aero-menu-tiles** ([aero_menu_tiles.c](../src/aero_menu_tiles.c)): 21
  functions; menu fades, flashing colours, tile and sprite drawing, background
  tiles and fill rectangles.
- **aero-menu-setup** ([aero_menu_setup.c](../src/aero_menu_setup.c)): 12
  functions; options menu, footer and border setup, menu pad input, record
  reset and controller pak notices.
- **aero-car-setup** ([aero_car_setup.c](../src/aero_car_setup.c)): 14
  functions; car initialisation and reset, support and ground searches, angles,
  rotation, model placement and speeds.
- **aero-car-physics** ([aero_car_physics.c](../src/aero_car_physics.c)): 2
  functions; car drag, thrust, boost heat, hover, steering and wall contact
  forces.
- **car-motion** ([aero_car_motion.c](../src/aero_car_motion.c)): 8 functions;
  car lean and nose attitude, force and speed limits, grid placement, bearings,
  control playback, and route planes.
- **car-lighting** ([aero_car_lighting.c](../src/aero_car_lighting.c)): 14
  functions; per-course car light colors and directions, special light
  sections, and over-water marks.
- **car-collision** ([aero_car_collision.c](../src/aero_car_collision.c)): 8
  functions; sphere-triangle wall collision, impact levels, and section
  boundary planes.
- **early-disk-interrupt**
  ([aero_early_disk_interrupt.c](../src/aero_early_disk_interrupt.c)): 0
  functions; Disk drive interrupt, reset and cartridge event of the older SDK
  in the Japanese ROM.
- **stopwatch** ([aero_stopwatch.c](../src/aero_stopwatch.c)): 0 functions;
  Unused time measurements left in the Japanese ROM.
- **car-separation** ([aero_car_separation.c](../src/aero_car_separation.c)): 1
  functions; car-to-car contact test, push direction, and impact grading.
- **pak-access** ([aero_pak_access.c](../src/aero_pak_access.c)): 8 functions;
  Controller Pak session setup, note listing, pak queries and repair, and the
  rumble test.
- **ghost-pak** ([aero_ghost_pak.c](../src/aero_ghost_pak.c)): 8 functions;
  saved ghosts on the Controller Pak: note creation, headers, checksums,
  saving, and loading.
- **save-file** ([aero_save_file.c](../src/aero_save_file.c)): 10 functions;
  EEPROM save format, default records, checksums, verification, and unlock
  validation.
- **pak-text** ([aero_pak_text.c](../src/aero_pak_text.c)): 7 functions;
  Controller Pak font text, numbers, note names, and the stick pointer.
- **pak-menu** ([aero_pak_menu.c](../src/aero_pak_menu.c)): 3 functions;
  Controller Pak manager opened with start held: note list, deletion, and pak
  repair.
- **scheduler** ([aero_scheduler.c](../src/aero_scheduler.c)): 9 functions; RCP
  scheduler creation, thread, clients, and retrace and completion events.
- **championship-reset**
  ([aero_championship_reset.c](../src/aero_championship_reset.c)): 1 functions;
  championship progress reset.
- **controller-setup**
  ([aero_controller_setup.c](../src/aero_controller_setup.c)): 22 functions;
  controller setup pages and their steering demonstration.
- **ghost-select** ([aero_ghost_select.c](../src/aero_ghost_select.c)): 6
  functions; ghost selection page state and input.
- **ghost-select-drawing**
  ([aero_ghost_select_drawing.c](../src/aero_ghost_select_drawing.c)): 13
  functions; ghost selection page drawing.
- **record-entry** ([aero_record_entry.c](../src/aero_record_entry.c)): 7
  functions; record name entry page.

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
