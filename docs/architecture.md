# Architecture

This project is a native PC program built around a translated N64 program.
The translated program is still the source of most game behavior. The
hand-written port supplies the pieces that the current runtime or renderer
does not provide.

## Main data flow

~~~text
USA ROM and optional Japan Rev A ROM
  |
  |  symbol map, TOML, patches
  v
N64Recomp and RSPRecomp
  |
  v
RecompiledFuncs/, RecompiledFuncsJP/, src/aspMain.cpp (generated, ignored)
  |
  +--------------------+
  |                    |
  v                    v
hand-written port   librecomp and ultramodern
  |                    |
  +----------+---------+
             v
       aerogauge_modern
             |
       SDL input/window/audio
             |
       RT64 display-list renderer
~~~

The ROM is needed for both the generated functions and the runtime ROM
reader. A release user does not run the recompiler. A source developer does.

One executable selects the regional program and overlay table by the normalized
ROM hash before game threads start. Recovered functions select the corresponding guest
addresses through src/aero_region.h. Both regions share the identical audio RSP
program; save identities and state files remain separate.

## Guest and host boundary

| Area | Guest side | Host side | Owner |
| --- | --- | --- | --- |
| Game code | Recompiled N64 instructions and original data addresses | Generated C/C++ functions | N64Recomp plus ROM evidence |
| Main memory | Low 8 MiB of guest RDRAM | Host byte buffer | Runtime; port code may read it through MEM helpers |
| OS services | libultra calls in the translated code | ultramodern and librecomp implementations | Runtime submodule |
| Mods | Runtime-loaded guest code and packaged content | librecomp package manager, RecompFrontend manager, and AeroGauge texture callbacks | Runtime plus `src/aero_mods.cpp` |
| Window and input | N64 controller records | SDL window and RecompFrontend input profiles | src/main.cpp and RecompFrontend |
| Graphics | N64 VI registers and display lists | RT64 swapchain and graphics API | RT64 plus src/rt64_renderer.cpp |
| Audio | RSP audio tasks and AI buffers | RSPRecomp output, SDL audio queue | src/aspMain.cpp and src/aero_audio.cpp |
| Saves | EEPROM and Controller Pak requests | Files in the application save directory | librecomp and src/aero_pak.cpp |

Guest code must not assume that a host pointer is a stable N64 pointer. Host
code must not read guest values with ordinary PC byte-order rules. Use the
N64Recomp memory helpers for guest words, halfwords, and bytes.

## Threads and ownership

The exact runtime thread implementation belongs to N64ModernRuntime. The
important ownership rules for this repository are:

| Thread or callback | Owns or does | Must not do |
| --- | --- | --- |
| SDL main thread | Pumps SDL events, updates RecompFrontend input state, applies window changes and the menus' on-screen keyboard requests, and sends rumble commands | Call SDL from an arbitrary game thread; copy a save-state |
| Game thread(s) | Run generated and recovered game functions, including the port seams they call | Treat native thread contexts as guest memory that can be restored |
| VI callback | Observes VI timing, framebuffer swaps, scene changes, and test limits | Become a second graphics owner |
| Graphics thread | Receives a graphics task and sends its display list to RT64 or the headless renderer | Mutate game logic to make a capture look right |
| Config write worker | Coalesces queued settings changes and rewrites graphics.json and enhancements.json | Touch SDL, guest memory, live renderer state, or the main-thread config snapshot |
| Audio path | Runs the generated audio microcode and queues PCM | Assume a missing host audio device means the game has no audio work |
| Save worker | Publishes EEPROM file updates through the runtime | Be used as a general-purpose port-state store |
| RT64 internal threads | Interpret display lists and present frames; the present thread runs RecompFrontend's draw hook, which processes queued menu events and lays out the menus | Be given SDL window ownership; call SDL from the draw hook |

The SDL main thread owns event pumping and RecompFrontend's input-state update.
The game thread reads the resulting profile mapping through the runtime input
callback. This keeps SDL calls off the game thread.

RecompFrontend's menus run on RT64's present thread: the draw hook drains the
SDL events the main thread queued, feeds them to RmlUi and renders the result.
Anything there that needs SDL is recorded and handed back to the main thread.
The on-screen keyboard is the case today: RmlUi's request is queued by patch
0071 and `aero::menu::update()` applies it. See
[touch input](frontend.md#threads).

The game updates at its native cadence. The VI timing callback runs more
often than the 30 fps gameplay update in the current ROM. RT64 may present
interpolated frames between game updates. An interpolated frame is a renderer
feature; it is not an extra game update.

N64ModernRuntime loads enabled code packages when the game starts. Its content
callbacks publish texture paths to AeroGauge, and RT64 applies them on the
renderer thread. The package manager and its Settings tab come from the pinned
runtime and frontend submodules; [Modding](modding.md) documents the game ID,
package types, and function-protection rules.

## Generated code

The normal translation boundary is:

| Input | Output | How it changes |
| --- | --- | --- |
| ROM and scripts/gen_syms_toml.py | aerogauge.syms.toml | Generated symbol table; review the diff and do not edit the output |
| ROM and scripts/gen_syms_toml.py | aerogauge.us.toml | Generated native routes and stubs; review the diff and do not edit the output |
| Japan Rev A ROM, scripts/japan_rev_a.py, and scripts/gen_syms_toml.py --region jp | aerogauge.jp.syms.toml and aerogauge.jp.toml | Generated symbols, native routes, and stubs; regenerate and review |
| RSP symbol and microcode evidence | aspMain.us.toml | Hand-maintained RSPRecomp input |
| ROM and aerogauge.us.toml | RecompiledFuncs/ | Regenerated by N64Recomp |
| Japan Rev A ROM and aerogauge.jp.toml | RecompiledFuncsJP/ | Regenerated by N64Recomp with namespaced game functions |
| ROM and aspMain.us.toml | src/aspMain.cpp | Regenerated by RSPRecomp |
| force_stub.txt / force_stub.jp.txt and scripts/gen_syms_toml.py | Stubs in aerogauge.us.toml / aerogauge.jp.toml | Region-specific hand-maintained lists; unknown function names fail generation |

The generated directory is a build product. Do not fix generated C by hand.
Change its input, regenerate it, and review the generated diff only as
evidence of the input change.

The current symbol generator uses discovered calls and IDO-style stack
prologues to propose function boundaries. That is a bootstrap method. A
plausible name or boundary is not proof. Open a regular issue for an
uncertain boundary while it is being worked out, then move the confirmed rule
into the source, focused test, or ROM reference.

## Native functions and patches

The game TOML marks some functions as stubs and routes others to named source
functions. A recovered function runs with the live guest-memory buffer and
recompiled context, and calls port behavior through an explicit seam. There
are no instruction hooks; see
[dispatch without hooks](decompilation.md#dispatch-without-hooks).

Dependency patches are separate. The current build applies these patches to
pinned public submodules:

| Dependency | Local changes |
| --- | --- |
| N64ModernRuntime | Scheduler and VI behavior, save-state thread-context relink, PI completion messages, synchronous non-graphics RSP handling, EEPROM flush on exit, snapshot reads of the live graphics configuration, event/deadline waits for the main and graphics loops |
| RT64 | Angular-velocity-aware matching, sky backdrop handling, split-screen wide viewport handling, view/projection decomposition pivot, overscan aspect detection |
| RT64's Plume submodule | MinGW Direct3D 12 ABI compatibility |

The full list and patch order are in the
[patch inventory](../patches/README.md) and [BUILDING](../BUILDING.md). Patch
contents are part of the build contract. A dependency change is not complete
until the patch, build scripts, tests, and stable reference agree.

## Current port-side replacements

The most important native pieces are:

- aero_config owns persistent JSON settings, the main-thread snapshot, and the
  debounced background writer that persists settings changes off the main thread.
- aero_menu owns the RecompFrontend settings overlay and its main-thread
  action queue. The same code is built on the Windows, Linux, and Android
  paths; Android supplies a native lifecycle bridge and hides desktop-only
  window controls.
- aero_audio connects generated aspMain output to SDL audio. Headless runs use
  a virtual audio FIFO for game backpressure.
- aero_pak provides one raw 32 KiB Controller Pak image for Controller 1.
- aero_hud_widescreen rewrites selected display-list commands and one matrix
  for the widescreen HUD.
- aero_course_registry and aero_render_nodes own the retail course registration
  and node drawing. aero_full_track registers course geometry beyond the
  original three-zone visibility window through two seams in the registrars.
- aero_frame_render owns the game's frame arenas and submits each graphics task.
- aero_savestate copies the low 8 MiB guest-memory image at a settled frame
  boundary for debugging.
- aero_warp and aero_turbo_boost provide developer/test input paths.

These are not all equally mature. The configuration and audio paths are used
by the current release. Full-course rendering, save-state loading, and the
widescreen display-list rewrites still have broader validation work.

## Guest-memory writes are transitional

Several port features write directly into guest memory:

1. full-track mode builds synthetic display lists in an unused high RDRAM
   region and links them into game-owned node lists;
2. craft reflections and the modern effects build display lists in the same
   region, which `src/aero_reserved_memory.h` divides, and
   `src/aero_scene_overlays.cpp` links them in before the race display;
3. the HUD pass re-emits commands and changes a matrix through the game's
   display-list cursor; and
4. save-state loading copies a snapshot over the low 8 MiB and repairs a
   small set of native thread-context references.

This works only because the current ROM layout, allocator use, byte order,
thread timing, and display-list shape were measured together. It is fragile.
An address, buffer size, pointer lifetime, or background task can change the
result. These writes are transitional infrastructure, not a design target.

The intended path is:

~~~text
ROM evidence
    -> stable names and symbols
    -> decompiled/source-level game code
    -> explicit source patch or named code-mod seam
    -> versioned mod and asset interfaces
~~~

A change to game behavior recovers the complete owning function first. Its new
port seam must document:

- the exact ROM evidence;
- which thread calls it;
- which guest addresses it reads or writes;
- the byte-order and bounds assumptions;
- how it fails closed; and
- a regression test or capture.

Do not add a general-purpose guest-memory API just to make a new feature
convenient. Ask whether the behavior belongs in decompiled game code, a
runtime service, RT64, or a future mod interface.

## Renderer boundary

RT64 owns display-list interpretation, native presentation, resolution,
aspect-ratio handling, interpolation, extended GBI commands, and texture
replacement. The port owns the wiring from ultramodern, the SDL window
handle, the game's ROM-specific display lists, and the settings snapshot.

The custom RT64 changes and their upstream status are recorded in
[the renderer reference](reference/renderer.md). The short rule is:

- a game-specific display-list workaround belongs in the port or ROM patch;
- a general renderer bug needs an isolated test and an upstream proposal; and
- a host compiler compatibility fix must stay small and be removed when the
  pinned upstream supports the same compiler.

The headless software renderer in stub_renderer.cpp is a test and capture
instrument. It is not the long-term player renderer.

## Audio and saves

The current audio path is:

~~~text
generated game audio task
    -> generated aspMain RSP code
    -> AI buffer callback
    -> byte-order correction and SDL queue
~~~

The current save path is:

~~~text
game EEPROM or Controller Pak call
    -> librecomp save service or aero_pak native replacement
    -> per-user save file
~~~

The save-state feature is different from game saves. It is a developer
snapshot of guest memory. Native stacks, native registers, and background
work are not serialized. Only use it at a settled frame, and treat a
windowed load during live rendering as unsafe until the open issue is fixed.

## Failure and shutdown model

The port owns the process; the runtime owns the game threads. Shutdown is a
handshake between the two, and it runs in four phases:

1. Stop new work. The runtime publishes a shutdown flag and releases every
   guest thread, so no new guest work starts and the parked guest threads wake
   up. A guest thread that is already running keeps running translated code
   until its next blocking point, where it observes the flag and unwinds.
2. Complete or cancel the outstanding tasks. The guest threads unwind out of
   their translated entry points; the audio path stops accepting new
   submissions; the save service keeps running so an in-flight EEPROM write
   still completes.
3. Flush the ordinary stores, then join the owners. The EEPROM image and the
   settings file are written out while RDRAM is still valid. The guest threads
   are joined before RDRAM is released: a guest thread that is still running may
   still be executing translated code, and translated code reads and writes
   RDRAM. The runtime's own teardown then joins the graphics, VI, task, and
   saving threads, ends the renderer, and frees RDRAM.
4. Destroy the renderer, window, and device resources. The renderer context
   belongs to the runtime's graphics thread and is released by the runtime
   teardown. The SDL window and the audio device belong to the port and are
   released by the port once the runtime teardown has returned.

Joining threads lets each one run its `thread_local` destructors. The MinGW
build links src/aero_thread_exit.c with `-Wl,--wrap=__cxa_thread_atexit` so
those destructors run before GCC's emulated thread storage is released (GCC
bug 80816); without it, phases 3 and 4 corrupted the heap. RT64's worker
threads publish their run flags before starting and clear them under the
mutex they wait on (patch 0064), so every join in phase 3 wakes its thread.

The runtime never decides how long a shutdown may take. The port owns the
deadline, and a join that does not finish in time means the guest threads are
still running, so RDRAM and the device resources must not be released. That
case falls back to the bounded exit below.

The bounded exit is still the exit for the headless VI cap, for the stall
watchdog, and for a coordinated join that ran out of time. It ends the process
with _Exit after flushing EEPROM and any queued settings write. The settings
flush is explicit because _Exit skips static destruction, which would
otherwise discard a change still inside the config write worker's debounce
window. Avoiding the unwind also keeps runtime memory alive while generated
game threads still exist, so it is suitable for a bounded test, not proof that
normal game-thread shutdown is solved.

The crash handler is the deliberate exception: it ends the process from a signal
or exception context where taking the settings lock is not safe, so a crash
discards any change still inside the debounce window. That is a property of the
deferred writer, not something the flush path can cover.
