# Testing

## Automatic pull-request checks

Every push and pull request runs workflow linting, documentation and whitespace
checks, the shared patch inventory and application tests, generated-file guard
and consistency tests, Android build-script checks, host-test registration
checks, and the explanatory-comment ratchet. Build-system changes also
configure the full target graph without ROM output on x64 and ARM64 Linux,
then build the patched RecompFrontend and run the `frontend_navigation_*`,
`frontend_touch_scroll` and `frontend_screen_keyboard` tests;
lifecycle and dependency-patch changes run the renderer/platform contract
suite with skips treated as failures. These checks also run for changes
confined to tests or build scripts.

The Linux and Windows host jobs build the registered dependency-free suite
without ROMs, submodules, SDL, or a renderer. The suite includes the input
trace parser, record/replay runtime modes, and harness-result writer along with
the older startup, input, logging, renderer-worker, and policy tests. Target
definitions are shared with the full build in cmake/HostTests.cmake. To run
this tier locally:

~~~text
cmake -S . -B build/host-checks -DAERO_HOST_TESTS_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host-checks --config Release --parallel 2
python -B scripts/check_host_tests.py build/host-checks
~~~

A cold full configure must not register tests whose extraction inputs come from
generated ROM output (CMake labels those tests `rom_backed`), and `src/main.cpp` must parse both with and without
`AERO_JAPAN_SUPPORT`. The path-scoped build-contract workflow checks this on
x64 and ARM64 Linux. The ARM64 run also requires the directory-level
`-ffp-contract=off` compile policy in the `src/main.cpp` compile command:

~~~text
python -B scripts/dependency_patches.py --platform linux
cmake -S . -B build/cold -G Ninja -DCMAKE_BUILD_TYPE=Release
python -B tests/test_cold_configure.py build/cold
~~~

The runner compares CTest's actual registration with tests/host_test_names.txt
before executing tests. Removing or unexpectedly adding a test fails the check;
update the reviewed roster when intentionally changing this tier. The current
names are full_track_policy, guest_byte_loads, gyro_steering, hud_shift_scale,
input_cadence,
input_trace, input_replay_unconfigured, input_replay_invalid,
input_replay_record, input_replay_playback, input_replay_stay,
input_replay_delay, harness_report, harness_report_failed_replay, startup_mode, rom_startup, launcher_cli,
user_data_dir, controller_db, dev_warp_chord, logging_policy, render_workers,
render_health, and race_pacing.

Run the tooling regressions with:

~~~text
python -B scripts/dependency_patches.py --check
python -B tests/test_dependency_patches.py
python -B tests/test_generated_files.py
python -B tests/test_host_checks.py
python -B tests/test_comment_ratchet.py
python -B scripts/check_comments.py
python -B tests/test_readability.py
python -B scripts/gen_guest_functions.py --check
python -B scripts/check_readability.py
python -B -m unittest tests.test_game_scenario tests.test_automation_harness
python -B tests/test_android_build.py
python -B -m unittest tests.test_required_unittests tests.test_cold_configure_contracts
~~~

A full build registers the scenario-runner and integration-contract pair as the
`game_automation_contracts` CTest entry, so release runs cannot skip them
silently. The automation test compiles the input, retrace and exit callbacks from
`src/main.cpp` with the real replay runtime and result writer, and lets the real
scenario runner launch that program, so the C++ writer and the Python reader must
agree. It needs g++, but no ROM, SDL or GPU. `check_readability.py` rejects unnamed
functions, addresses, and offsets in `src/`; see
[Names, addresses, and offsets](decompilation.md#names-addresses-and-offsets).
The patch tests cover repeated application, already-applied prefixes,
and local edit preservation. The generated-file tests exercise both regional
outputs and both path separator styles. They also verify missing required
inputs fail and that generation mismatches restore the developer's original
output bytes.

Trusted desktop release jobs run this check after obtaining the ROMs and before
any build step can regenerate the tracked outputs:

~~~text
python -B scripts/check_docs.py --require-generated us jp
~~~

This regenerates and compares both regions' tracked TOML outputs, preserving the
working files. Required mode fails when either ROM or tracked output is missing.
Ordinary documentation checks skip unavailable regions explicitly, so public
pull requests need no private ROM access. Full CTest, ROM-backed, renderer, and
device checks below remain separate from this small automatic host tier.

## Miyoo Mini checks

The [Miyoo Mini build](miyoo.md) has its own ROM-free tests:

~~~text
python -B -m unittest tests.test_gen_miyoo_recomp tests.test_miyoo_audio tests.test_miyoo_held_frame tests.test_miyoo_pack tests.test_miyoo_renderer tests.test_miyoo_runtime
~~~

`tests.test_miyoo_runtime` needs `gcc -m32` (package `gcc-multilib` on Ubuntu)
and `make`, and is skipped without them. It compiles the handheld runtime
around a stand-in game and runs it. The Miyoo workflow installs the compiler and
treats a skip as a failure. The release workflow's `build-miyoo` job repeats the
tests, builds the real game from the private ROM, runs it for 600 video
interrupts on the PC build, packages the ARM build, and plays it into a race
under `qemu-arm` with `miyoo/tools/smoke_arm.sh`. Passing that job does
not establish correct graphics, sound or speed on a device.

## Android checks

Run `python -B tests/test_android_build.py` for the release publication rules and
the packaged asset layout. It runs the workflow's tag check for every
combination of publication and tag, requires every use of the release signing
secrets to sit in a publish-only step, requires the dry run to build a debug APK,
and applies the version pattern and code formula from `build.gradle` to the
dry-run version. Shared patch-series checks
are listed above.
Run `python -B tests/test_shader_endian_swap.py` for the Adreno byte-swap
regression, also registered as the `shader_endian_swap` CTest entry. It checks
that the expression patch 0023 adds compiles to `OpBitwiseXor` and not
`OpBitwiseOr` at both optimization levels the build uses, and that the
checked-out `FbCommon.hlsli` helper does too. Both checks need the dxc
submodule. An initialized `lib/rt64` submodule that still uses the rejected
spelling fails this test rather than skipping it, because the supported build
scripts apply patch 0023 before compiling.
The ROM-import test uses the real Java import class with your local ROM:

```sh
javac -d build-android/tests android/app/src/main/java/io/github/alondero/aerogaugerecomp/RomImport.java tests/android/RomImportTest.java
java -cp build-android/tests io.github.alondero.aerogaugerecomp.RomImportTest "AeroGauge (USA).z64"
```

It verifies all three byte orders and that corrupt, short, oversized and
interrupted imports preserve the installed file. No ROM data is embedded.

`python -B -m unittest tests.test_android_launcher` checks that every launcher
file picker uses a routed request code and that the launcher's theme, logo and
fonts exist. With a JDK it also
runs `tests/android/PickerResultsTest.java` and `tests/android/TouchModeTest.java`
on the host JVM, and compiles the launcher's own result, restore, row and touch
methods into `tests/android/LauncherActivityTest.java` with stand-in Android
classes. That run checks that each picked document reaches its action, that saves
are replaced only after confirmation, that dividers follow their rows, and that
the game reads the touch setting the launcher writes. It does not compile
resources or draw the launcher; build the APK for that.
Run `android/gradlew -p android :app:lintDebug` for Android static checks after
preparing dependencies. See [Android acceptance checks](android.md#acceptance-checks)
for the required device workflows; record actual outcomes and untested cases.

The test suite has three levels:

1. host tests that use synthetic data and do not need a ROM;
2. ROM-backed tests that run generated game functions; and
3. end-to-end tests that start the real executable with a window, audio
   device, graphics device, or debugger.

A test that is skipped because its prerequisite is missing does not prove that
the missing behavior works. Record the skip reason in the issue or pull
request that owns the change.

## PS5 checks

Run `python -B -m unittest tests.test_ps5_package` for the package definition,
regional recompilation, patch-series, toolchain, and release-publication rules.
These are host tests; they do not compile the PS5 ELF or prove console behavior.

`python -B -m unittest tests.test_ps5_sdl` compiles the pinned SDL PS5 video,
sound, and controller sources on a Linux host against stub console APIs. It is
skipped until the pinned SDL checkout exists at `build-ps5/deps/SDL`. To fetch
only that dependency, run:

~~~sh
python3 -c "from scripts.build_ps5 import fetch_dependency; fetch_dependency('SDL')"
python3 -B -m unittest tests.test_ps5_sdl
~~~

A skip or host compile does not establish output on a console. Use the bundled
console-test title described in [PS5](ps5.md#run-the-console-test), record the
firmware and result, then update the firmware table only from that evidence.

## Texture pack checks

`texture_packs_us` and `texture_packs_jp` exercise the real runtime package
loader with temporary ZIP archives, without a ROM or graphics device. They
check manifest-less `.rtz` discovery (including a non-ASCII parent directory),
invalid ZIP and missing `.nrm` manifest errors, both regional game IDs,
startup loading, live enable/disable, priority changes, snapshot consumption,
and failed-load cleanup. Run them with:

~~~text
ctest --test-dir build -R "texture_packs_|frontend_settings|live_config|^user_data_dir$" --output-on-failure
~~~

`user_data_dir` also checks the path conversion shared by RT64's startup and
live texture updates: ASCII, spaces, non-ASCII characters, empty input, and
malformed UTF-8. Windows must reject unconvertible input without throwing;
POSIX retains native byte paths. A failed conversion must not become a
working-directory replacement source.

These tests establish package handling, not visual replacement. To check that
boundary, install a pack with a visible AeroGauge texture replacement through
the launcher, start a race using that texture, toggle the pack during play,
and confirm the artwork changes. Repeat with overlapping packs and change
their order: the earlier pack must win. Clear any legacy override first.

## Multiplayer checks


`launcher_cli` covers the desktop launcher's command-line contract: positional
and `--rom`/`--game` ROM paths, equals and separate-value forms, a `--data`
override, `RECOMPLAUNCHER_DATA` precedence, duplicate conflicting inputs, and
tolerance of unrelated launcher switches.

`gyro_steering` is a dependency-free synthetic sensor test for neutral and gyro
bias calibration, sensitivity, dead zone, return to center, recentering, invalid
and repeated timestamps, long sampling gaps, invalid readings, Android rotation
math, player isolation, and manual keyboard/gamepad/touch priority. Its sensor
axes and units follow SDL's sensor contract. `frontend_settings` and its Japanese
variant check unavailable-sensor controls, main-thread preference updates,
per-player persistence/reload, the recenter action, Easy Turbo independence,
and the port-owned Audio page: the master volume and mute are applied
immediately, the volume slider is disabled while muted, and both survive a
reload through enhancements.json.
`gyro_sdl_bridge` sends synthetic SDL sensor events through the real host bridge
with fake device discovery/assignment. It checks zero hardware timestamps,
independent simultaneous turns, disabling one player, background/resume,
reassignment, duplicate sources, stale delivery, and disconnect. It needs SDL
and frontend headers but no SDL library or driver. Its simulated controllers
start with reporting disabled and emit events only after both sensors have
been enabled. Capability discovery, successful/failed activation, reuse of
already enabled sensors, and settings-only schema synchronization are checked
separately. Rotation expectations use fixed physical gravity vectors matching
SDL's Android accelerometer remap, plus neutral and left/right steering checks.
These checks require no physical motion sensor and cannot establish driver
behavior or steering feel.

Physical gyro acceptance (record device, driver, connection mode, and outcomes):

- On an Android phone and a landscape-native tablet, calibrate while raised,
  verify neutral and both steering directions, vary sensitivity/dead zone,
  return to center, and recenter at a different resting angle.
- Rotate between landscape orientations, background/resume, open/close the
  Android action sheet, and interrupt sensor delivery. Steering must go neutral
  until fresh calibration; discarded background samples must not create a turn.
- Repeat with an assigned SDL motion gamepad. Disconnect/reconnect and reassign
  it between players. Calibrate each source independently in split screen; tilting
  one controller must not steer the other player. Android device motion must
  never steer Player 2.
- Verify keyboard, ordinary gamepad and touch overrides, settings capture, and
  Easy Turbo with gyro enabled and disabled. Check a host without sensors keeps
  ordinary bindings and disables motion activation.

These physical checks remain required before claiming device validation.

frontend_settings and frontend_settings_jp include SDL virtual gamepad checks
for assignment order, independent bindings on identical pads, stick isolation,
saved profile selections, keyboard/gamepad and shared-keyboard assignment,
reset behavior, and vacant disconnected slots. Reconnect checks exercise new
SDL instance IDs, reversed enumeration of identical models with distinct serials,
missing and duplicate serials, missed removal events, unchanged held P2 input
and selected profiles, and manual assignment cancellation and replacement.
The test executable wraps SDL_GameControllerGetSerial to supply deterministic
serials for SDL virtual pads, whose API has no serial field, and
SDL_GameControllerHasSensor to check that turning on Tilt steering reveals a
usable Set centre. This tests the
production registration and restoration code without proving any host driver's
physical identity stability. They construct the real Controls
player cards before assignment and verify the second shared-keyboard profile
starts empty. On Windows, the test closes and detaches its virtual pads but
retains SDL's global driver state until process exit: the pinned SDL 2.26.3 can
deliver a Windows Gaming Input callback after freeing its joystick lock during
shutdown. The tests do not validate physical driver teardown.
multiplayer_assists uses synthetic RDRAM to check simultaneous presses,
independent assist settings, launch controls, heat rejection, and per-player
rumble in both regions, including zero/default/maximum strengths, multiplied
player/event gains, simultaneous collisions and Turbo, event mutes, global
gates, and clearing pending feedback. frontend_settings and frontend_settings_jp
also verify queued per-player rumble edits, persistence/reload, menu refresh,
and missing, invalid, and out-of-range configuration fields.
sim_rate drives the recovered car physics at 30, 60, and 120 Hz without a ROM.
It compares speed, turn rate, lean, heat, boost length, and wall pushes with
the 30 Hz result, and checks that frame work runs once and that a contact or
section change lasts for its frame.
multiplayer_rom_input_us and multiplayer_rom_input_jp
run the ROM's own pad reader to verify neutral ports preserve player order.

Physical acceptance: assign two gamepads, edit each profile, select 2 Players,
and race in split screen. Check each player's steering, Turbo and launch assist
with the other assist disabled, collision rumble, pause/settings focus, and
disconnect/reconnect P1 while P2 holds controls and produces rumble. P1 must stay
neutral until its own pad returns; P2 must retain its port and rumble sink.
Repeat with two identical pads, reverse reconnect order, and use a pad or driver
without a serial to check the manual Assign players fallback. Check manual
reassignment clears the old reservation and rumble. Repeat with keyboard/gamepad
in both player orders and shared keyboards, restart to check saved bindings
and required fresh assignment, and check Android P1 touch with a P2 pad.

For Settings > Rumble & Motion, set Player 1's overall strength to 0 while Player 2
boosts and collides, then swap their settings. Try overall and event strengths
at 0, 50, and 100 (0 turns that event off), and collide during Turbo.
Unplug or reassign a vibrating pad; neither the old pad nor the new assignment
should retain old feedback. Repeat with a gamepad without a motor and with
keyboard/touch players to confirm their input still works. Restart to verify
saved strengths, then launch with AERO_RUMBLE=0 or AERO_RUMBLE_TURBO=0 and
check the affected controls are disabled without replacing saved preferences.
Physical motor strength and platform drivers require these manual checks;
synthetic RDRAM tests only verify the requested amplitudes and feedback state.
Virtual pads and synthetic memory do not establish physical rumble or visuals.

For Settings > Audio, move the master volume while music, effects and the
announcer play, then mute and unmute. Check that the game keeps synthesising
while muted, that the music/effects balance is unchanged, and that unmute
restores the level that was set before. Restart to verify the saved level and
mute state, then launch with AERO_MASTER_VOLUME=0 and check the slider is
disabled while the game is silent. Audible output and the absence of pops or
underruns require these manual checks; the host tests only verify the samples
the port hands to the device.

## CTest

When Japanese generated code is present, `car_lod_jp`, `scene_scissor_jp`, and
`controller_pak_rom_filesystem_jp` run the corresponding Japanese routines with
the same behavioral assertions as USA. `race_intro` and `race_intro_jp` compare
the recovered entry points with the original ROM bodies, checking the
display list and state at 4:3 and the expanded rectangles at wider aspects.
No game bytes are embedded in these tests.
`mod_guards` and `mod_guards_jp` check that each generated regional guard list
protects native replacements while leaving ordinary functions available to
mods, and that patch metadata remains valid after overlay registration.

`rom_equivalence_us` and `rom_equivalence_jp` run 55 recovered functions and
their original ROM bodies on the same randomized guest memory. They compare
persistent memory, ordered calls with their arguments and stack state,
callee-saved registers, and the order of the port seams. The stub callees also
change memory, so a value cached across a call is caught. The original bodies
come from a second translation in `build/rom_reference_us` and
`build/rom_reference_jp`, described in
[dispatch without hooks](decompilation.md#dispatch-without-hooks). Pass a ROM
path and a case name to run one function:

~~~bash
./build/test_rom_equivalence_us "AeroGauge (USA).z64" aero_update_car
~~~

`rom_differential_us_0` to `_11` and `rom_differential_jp_0` to `_11` run 1082 functions recovered
without hand-written cases. `tests/generate_rom_differential.py` derives every
argument and result register from the original call graph and translates all
original bodies with tracked memory. The runner mutates arguments and the memory
each original body reads, keeps inputs that reach new code, and compares touched
memory, results, callee-saved registers, and ordered calls. Some callees run
their original bodies and others are replaced by stubs that change memory. The
same tests cover the 47 library functions in `src/sdk`, which use a second
translation in `build/rom_sdk_reference_us` and `build/rom_sdk_reference_jp`
that also restores the bodies the runtime replaces. For those entries, half of
the inputs replace every callee with a stub. A
function fails when fewer than 5% of its inputs finish, or when a block only ran
with inputs whose memory overlapped. An input overlaps when the runner derived
an address from another one, or when two pointers the original read are equal;
a mismatch on it counts toward a limit of 2% instead of failing at once. Reads of a hardware register return values
chosen by the runner, and both bodies must make the same register accesses in the
same order. The compiler reports each comparison the
original makes, so the runner also tries values near its limits. A pass covers
only the blocks the run reached; the output lists the others. The tests use compiler
coverage and are not built on Windows. Tracked memory masks guest addresses, so
`tests/differential.h` rejects at compile time an access whose base and offset add
up to a 32-bit unsigned value; the port would read it 4 GiB past RDRAM. Run one function by name, with an optional
iteration count:

~~~bash
./build/test_rom_differential_us "AeroGauge (USA).z64" aero_filter_pad 100000
~~~

Fixtures for the scene, vehicle, render-node, course, and frame units are in
`tests/rom_cases_*.h`. A callee table entry can also name how many words the
callee reads or writes through each pointer argument, so matrices and counters
passed on the stack are compared too.
`frontend_settings_jp` runs the settings adapter with the Japanese region and
checks that initial Mods settings use its code-package compatibility ID.

`audio_gain` covers the host master gain with a stubbed device that captures
the queued samples. It checks that unity is an exact pass-through, that zero is
exact silence, that an intermediate gain rounds half away from zero and
saturates a full-scale sample, that the guest's source buffer is never
modified, that a guest buffer the game reuses is not attenuated twice, that a
concurrent gain change never mixes two snapshots inside one buffer, and that
the virtual AI drain keeps its backlog while muted.

After building with both ROMs, run the shared-executable regression:

~~~text
python -B tests/test_rom_regions.py --exe build/aerogauge_modern.exe --usa "AeroGauge (USA).z64" --japan "AeroGauge (Japan) (Rev A).z64" --all-courses
~~~

On Linux omit `.exe`. This uses temporary isolated data directories and tests both
swapped byte orders, all six course launches with full LOD/Easy Turbo enabled,
non-silent PCM, separate ROM caches, and cross-region save-state rejection.
Omit `--all-courses` for a shorter first-course check. These are headless checks;
they do not establish GPU visuals, physical-controller behavior, or audible
announcer quality.

The Windows release job explicitly builds both regions' car LOD, scissor,
Controller Pak, and race-intro tests, then runs them alongside the audio
submission test. Both Linux release matrix entries (x64 and ARM64) build
all targets and run every registered Linux CTest except `vi_special_features`,
which needs a desktop GPU. All desktop jobs run the full shared-executable
regression above with SDL dummy video/audio drivers before removing the
private ROMs.
Missing Japanese test targets fail the build; this coverage runs on release
workflow dispatch, not on the ROM-free pull-request documentation workflow.

The Android host import test accepts both normalized ROM paths:

~~~text
javac -d build/android-tests android/app/src/main/java/io/github/alondero/aerogaugerecomp/RomImport.java tests/android/RomImportTest.java
java -cp build/android-tests io.github.alondero.aerogaugerecomp.RomImportTest "AeroGauge (USA).z64" "AeroGauge (Japan) (Rev A).z64"
~~~

It also checks that a USA-only APK rejects Japanese imports before replacing
the installed file.

After a successful build, list the tests:

~~~bash
ctest --test-dir build -N
~~~

Run the available CTest suite with failure output:

~~~bash
ctest --test-dir build --output-on-failure
~~~

The current CMake file registers these tests:

| CTest name | Level | Needs |
| --- | --- | --- |
| audio_playback_buffering | Host | SDL2 test libraries; no ROM |
| audio_gain | Host | SDL2 test libraries; no ROM. Checks the host master gain: unity, zero, intermediate rounding, saturation, an untouched guest buffer, a reused guest buffer that is not attenuated twice, one gain per buffer under concurrent changes, an oversize request dropped without being read, and the virtual drain while muted |
| music_pack | Host | SDL2 test libraries; no ROM. Checks music pack manifests, Ogg Vorbis, FLAC, WAV and MP3 decoding from generated tones in `tests/fixtures/music`, damaged files, click-free loop points, final-lap cross-fades, game fades, the four volume buses, mixed output on 16-bit and float devices, and concurrent switching, muting and suspending |
| music_pack_race | ROM | Races headless with a generated pack. Passes when both the race song and the final-lap song start in order, the rendered music is not silent and the game shuts down cleanly. Takes about 35 seconds |
| filtering_and_haze | Host | No ROM. Checks that the filtering settings map to the renderer configuration, that unknown values keep the default, and that course haze keeps the original fog under Original, thickens with distance, leaves nearby track clear and survives the game's own fog encoding at every draw distance |
| haze_render | ROM | Draws the same Canyon Rush frames headless with haze Off and Subtle. Passes when changed pixels move towards the haze colour and the track beside the car stays clear. Takes about 25 seconds |
| modern_hud | Host | No ROM. Checks the Modern race display's data: unit conversion, split and time text, heat thresholds, sector and lap splits across restarts and courses, hiding while paused, broken readings, a frame shared between threads, and a circuit map that stays inside its box |
| drs_and_perf_overlay | Host | No ROM. Checks the dynamic resolution controller (limits, recovery, no oscillation at a steady load) and the overlay's frame ring, percentiles and rates |
| perf_overlay_rml | Host | RmlUi; no ROM, window or graphics device. Lays out the performance overlay in every mode and corner |
| enhanced_craft_lighting | Host | No ROM. Checks that craft light colours and directions stay in range, that the impact flash fades back to the exact light before it, that a restart, new course or rebuilt craft starts without the old glow, the Turbo and tunnel tints, and the reflection axes and picture |
| modern_fx | Host | No ROM. Checks exhaust ribbons, breaks after a teleport, wreck or restart, falling and bouncing sparks, fixed pools over 10,000 frames, the worst frame's size against its memory, and that Original emits nothing |
| modern_hud_rml | Host | RmlUi; no ROM, window or graphics device. Lays out the Modern and Minimal displays at five window sizes, three display sizes, with one or two players and with the widest values. Fails on overlapping or clipped panels and text, or when speed, Turbo, splits or the wrong-way banner do not follow the data |
| postprocess_config | Host | No ROM. Checks that Off sets every effect to exactly zero, that speed and Turbo drive the blur, that menus and pause are never blurred, and that custom strengths are clamped |
| postprocess_shaders | Dependency shader contract | Python 3, patched RT64 submodule and its bundled dxc; no ROM or graphics device. Compiles every effect pass for Vulkan and Direct3D 12 and rejects the operation Adreno drivers refuse. Runs `spirv-val` when it is installed |
| postprocess_render | Renderer | Linux with a Vulkan device, which can be a software one; skipped without. No ROM. Runs the real passes on a synthetic picture and measures the halo, blurred edges, sharp centre, vignette, brightness, matching results with anti-aliasing, and separation of split-screen views |
| race_qol | Host | No ROM. Checks the race options: skipping qualifying, pausing behind the menu, quick restart, custom lap counts, mirror mode and unlocking everything |
| experience_presets | Host | No ROM. Checks what each experience preset sets, how a preset is recognized, and the order of environment, preset and stored values |
| action_script | Host | No ROM. Checks parsing of `AERO_ACTION_SCRIPT` |
| camera_modernization | Host | No ROM. Checks the camera math: neutral settings keep the original view, dynamic field of view, shake decay, bank following and ultrawide correction |
| analog_and_coach | Host | No ROM. Checks pedal curves, trigger rules, auto-accelerate, drift-boost detection and the flight coach's lesson order |
| audio_sched_backlog | Host | N64Recomp headers; no ROM. Models the ROM scheduler's doAudio rules: a queued audio backlog drains on the first schedule with the recovery seam; the normal state, the `AERO_AUDIO_BACKLOG_DRAIN=0` kill switch, and invalid pointers are unchanged |
| audio_sequence_open | Host | N64Recomp headers; no ROM. Calls the recovered sequence parser with guest addresses whose high bit is set, checking the parsed track table, cursor, initial track delta and tempo division |
| audio_decoder_commands | Host | N64Recomp headers; no ROM; not built on Windows. Calls the recovered decoder with a command list that overlaps its wave, book, loop state or decode state, checking that each command stores its first word before it loads the address for the second, as the ROM does at 0x80072488, 0x8007238C and 0x800723EC |
| guest_address_guard | Host | Python 3, the C compiler and N64Recomp headers; no ROM. Compiles every tracked memory macro with valid addresses, and checks that an int32_t base with a uint32_t offset is rejected |
| draw_distance | Host | N64Recomp headers; no ROM. Calls the shipped `guPerspectiveF` replacement with synthetic RDRAM: the original frustum, an extended and an unlimited far plane, unchanged fog normalization, and degenerate planes |
| warp_gating | Host | N64Recomp headers; no ROM. Calls the shipped warp seam with synthetic RDRAM and a stand-in course loader |
| aspect_overscan and viewproj_decompose | Host | RT64 headers and math sources from the initialized submodule; no ROM or graphics device |
| shader_endian_swap | Dependency shader contract | Python 3, patched RT64 submodule and its bundled dxc; no ROM or graphics device |
| controller_accessories | Host | No ROM |
| input_stick_scaling | Host | Runtime input source from the initialized submodule; no ROM |
| input_cadence | Host | 250 Hz SDL-bridge deadline and stall recovery; no ROM or SDL |
| render_workers | Host | No ROM; `AERO_RT64_WORKERS` accepts exactly three decimal counts from 0 to 64 and rejects anything else as a whole |
| render_health | Host | No ROM or graphics device; synthetic timing for the slow-rendering warning, its likely-stall choice, repeat limit and recovery, and driver version decoding |
| race_pacing | Host | No ROM or graphics device; synthetic timing for the end-of-race pacing line: late frames, pauses, slow display lists and an unfinished race |
| guest_byte_loads | Host | Merged guest byte loads read the right address under the host compiler; catches the Clang 17 and 18 defect described in [PS5](ps5.md#the-race-entry-crash); no ROM |
| gyro_steering | Host | Synthetic calibrated motion steering and manual input; no ROM or SDL |
| texture_pack_download | Host | Release selection, SHA-256, staged download and pending-update install with a fake transport; N64ModernRuntime's JSON header, no ROM or network |
| http_client | Host | The real HTTP client against `tests/http_client_server.py` on the loopback address: redirects, error replies, refusal and cancellation of stalled requests; Python and, on Linux, libcurl |
| gyro_sdl_bridge | Host | Real SDL bridge with synthetic events/devices; SDL and frontend headers, no ROM or driver |
| eeprom_exit_flush | Runtime host | Built N64ModernRuntime |
| rsp_task_submission | Runtime host | Patched N64ModernRuntime; no ROM or audio device |
| shutdown_contract | Runtime host | Patched N64ModernRuntime; no ROM, renderer, or SDL |
| main_thread_event_wait | Runtime host | Patched N64ModernRuntime; no ROM, renderer, or SDL. Checks deadline expiry, immediate consumption of a published wake, and a concurrent wake |
| runtime_idle_waits | Dependency runtime contract | Initialized N64ModernRuntime submodule and g++; no ROM. Runs the patched main loop and graphics thread: input cadence without polling or catch-up, wakes on game start and quit, and a graphics stop that waits for the main loop |
| racer_shadow_depth | Host | Synthetic RDRAM and runtime OSTask type; no ROM or renderer |
| racer_shadow_pipeline, racer_shadow_pipeline_jp | Host | Recovered race drawing functions with a synthetic scene and render-mode table; no ROM or renderer. Also checks that the scene effects command sits between the course and the race display in every view, and is absent when effects are Off |
| hud_shift_scale | Host | No ROM |
| hud_messages | Host | RT64 headers from the initialized submodule |
| race_intro | ROM-backed | Generated regional code and RT64 headers |
| full_track_policy | Host | No ROM |
| full_track_culling | Host | No ROM. Checks the picture's edges at three aspect ratios, camera motion, the previous frame's view, bounds, and that a broken camera hides nothing |
| guest_overlays | Host | N64Recomp headers; no ROM. Runs the reflection, culling bounds and race display capture code on a made-up guest memory: which craft parts reflect, and display lists or routes that are misaligned, endless or too long, and a map that follows the whole circuit where the computer drivers' route skips a corner or stops |
| startup_mode | Host | No ROM; asserts the desktop startup default and the AERO_LAUNCHER=1 opt-in |
| rom_startup | Host | No ROM; explicit-path precedence, local/cache ordering, noninteractive failure, picker retry and cancellation |
| rom_picker_init_failure, rom_picker_open_failure, and rom_picker_prompt_failure | Host | Real startup adapter with SDL/NFD fixtures that fail the prompt or picker; checks stderr, non-cancel failure status, and dialog/cleanup counts; dependency headers, no ROM or desktop |
| rom_picker_quit, rom_picker_browse_cancel, rom_picker_browse_success, rom_picker_retry_quit, rom_picker_exe_fallback, and rom_picker_working_before_exe | Host | Real startup adapter with scripted SDL/NFD fixtures; checks Browse/Quit, picker cancel, a Unicode selection that imports successfully, invalid-pick retry, executable-directory fallback, and working-directory precedence; dependency headers, no ROM or desktop |
| rom_picker_explicit_invalid_no_dialog | Host | Real startup adapter with scripted SDL/NFD fixtures; checks that an invalid explicit ROM path exits through diagnostics without opening any interactive dialog; dependency headers, no ROM or desktop |
| shader_cache | Host | RT64 sources; no ROM or graphics device. Checks that the shader cache survives a round trip and that a missing, damaged, truncated or outdated file is refused, and that a failed write keeps the previous file |
| full_track_registration and full_track_registration_jp | Host | Synthetic sparse course tables and 150-object registration in both regional address layouts; runtime headers, no ROM |
| turbo_boost_gate | Host | No ROM |
| control_tape | Host | No ROM |
| logging_policy | Host | No ROM. Checks the logging switches: an invalid `--log-level` is rejected, the console threshold follows the requested level, the session file keeps `info` and above even when the console is narrowed, and records below the file threshold never reach the file. It also checks that a logging switch and the value of a space-separated `--log-level` are never reported as the port's own argument, so neither can become the ROM path |
| crash_report | Host | Linux only, no ROM. Forks a child that installs the crash handler and dereferences a bad pointer; checks the report names the signal, the faulting address and a non-null faulting instruction, so a fault can be located in the program file whatever its load address. This is the information a PS5 player report has to carry |
| frontend_settings | Host | RecompFrontend and SDL2 test libraries; no ROM |
| frontend_settings_full_track_override, frontend_settings_draw_distance_override, and frontend_settings_car_detail_override | Host | Same libraries, one launch override each; checks which Graphics option locks, that quality choices still match, and that the override never reaches graphics.json; no ROM |
| frontend_navigation_wrap | Host | Real RecompFrontend/RmlUi directional events and nested single-item wrapping; no ROM or graphics device |
| frontend_navigation_candidates | Host | Real RecompFrontend/RmlUi wrapping with multiple candidates including the current focus; no ROM or graphics device |
| frontend_navigation_entry | Host | Real RecompFrontend/RmlUi navigation from a focused container into live children; no ROM or graphics device |
| frontend_navigation_rebuild | Host | Real RecompFrontend/RmlUi events after replacing a focused container's descendants; no ROM or graphics device |
| frontend_navigation_grid | Host | Real RecompFrontend/RmlUi grid navigation to and from a focusable empty row; no ROM or graphics device |
| frontend_navigation_removal | Host | Real RecompFrontend/RmlUi navigation after removing direct and flattened descendants; no ROM or graphics device |
| frontend_touch_scroll | Host | Patch 0068's touch dispatch and gesture with real `SDL_Event` values over a headless RmlUi layout; SDL headers only, no ROM, window or graphics device |
| frontend_screen_keyboard | Host | Patch 0071's on-screen keyboard request path through real RmlUi text focus, and the SDL calls the main thread would make, recorded; SDL headers only, no ROM, window or graphics device |
| live_config_updates | Host | Runtime headers; no ROM |
| graphics_config_threadsafe | Host | Runtime source from the initialized submodule; no ROM |
| user_data_dir | Host | No ROM |
| controller_db | Host | No ROM or SDL; checks `gamecontrollerdb.txt` discovery order and deduplication |
| controller_db_sdl | Host | Real SDL2 virtual joystick; checks startup mapping load, `platform:` tag requirement, and override precedence |
| dev_warp_chord | Host | No ROM or SDL; the developer warp chord requires both modifiers, selects one track per press, and re-arms after a release |
| controller_pak_rom_filesystem | ROM-backed | Generated functions and the accepted ROM |
| controller_pak_equivalence_us, controller_pak_equivalence_jp | ROM-backed | Recovered Controller Pak file code and the original ROM bodies run the same random sequences on a simulated pak with one to three banks, damaged blocks and failed transfers; results, transfers, pak contents and guest memory must match |
| car_scenes_us, car_scenes_jp | ROM-backed | Recovered car attitude, collision, section and lighting code and the original ROM bodies run on 20,000 generated cars, walls and course sections; memory and results must match, and every reachable collision block must run |
| scene_scissor | ROM-backed | Recovered scene viewport builder compared with the original ROM body |
| rom_differential_us_0..11 / rom_differential_jp_0..11 | ROM-backed | Recovered functions compared with the original ROM bodies on coverage-guided inputs; needs the matching ROM and is not built on Windows |
| rom_equivalence_us / rom_equivalence_jp | ROM-backed | Recovered scene, HUD, message, input, car, standings, scheduler, render-node, course and frame functions compared with the original ROM bodies; needs the matching ROM |
| car_lod | ROM-backed | Recovered car visibility, model and animation compared with the accepted ROM |
| vi_special_features | End to end | Python 3, ROM, executable, and a working RT64 graphics device |
| rom_startup_e2e | ROM-backed | Python 3, executable and the USA ROM in the repository root when CMake configures; also uses the Japanese ROM in a dual-region build |
| savestate_roundtrip | End to end | Windows, ROM and executable; headless path |
| savestate_hotkey | End to end | Windows desktop, ROM, executable, and keyboard focus |
| audio_intro_playback | End to end | Windows desktop, ROM, executable, and usable audio device |
| haptics_race_e2e | End to end | Windows, ROM, executable, gdb.exe, and a run that reaches the race |
| turbo_boost_e2e | End to end | Windows, ROM, executable, and gdb.exe |
| d3d12_target_memory | Host | Windows and a Direct3D 12 device with tiled resources tier 2; no ROM. Checks that 4K color and depth targets are not one large allocation, that every drawn pixel survives a resolve and readback, and that small targets keep the ordinary allocation |
| audio_task_crash | End to end | Windows, ROM, executable; headless audio path |
| play_logging_quiet | End to end | Windows, ROM, executable, and a working RT64 graphics device |
| coordinated_shutdown | End to end | Windows, ROM, and executable; headless path |
| window_close_shutdown | End to end | Windows desktop, ROM, executable, and a working RT64 graphics device |

The ROM-backed tests are only added when RecompiledFuncs exists at configure
time. Re-run CMake after generating the functions if they are missing from
CTest. The Windows tests are only added on Windows. play_logging_quiet and
coordinated_shutdown are also only added when the ROM exists during
configuration.

`frontend_navigation_wrap` sends real RmlUi directional events through nested
single-item groups and checks that wrapping retains the current focus.
`frontend_navigation_candidates` verifies that wrapping still chooses the
nearest other control when the destination contains the current focus.
`frontend_navigation_entry` checks entry into a focused container's live
children before and after caching them. `frontend_navigation_rebuild` checks
immediate cache invalidation when a hidden container's children are deleted,
retention of a focusable empty container, and entry into replacement children.
`frontend_navigation_grid` checks movement to and from a focusable empty row
without indexing a nonexistent child.
`frontend_navigation_removal` checks cache invalidation for direct children and
descendants flattened into an ancestor navigation list. The cache assertions
use the frontend's public accessor so allocator reuse cannot mask freed pointers.
All six tests also check normal row/column movement in all four directions.

`frontend_touch_scroll` sends real `SDL_Event` values through
`recompui::detail::route_touch_event`, the patch 0068 function the patched
`ui_state.cpp` calls for each queued event, over a headless RmlUi context holding
a scrolling list, a draggable handle and a horizontally scrolling strip. Events
the function does not consume go on to RmlUi as RmlUi's SDL backend would pass
them. The test owns RmlUi's clock so smooth scrolling is deterministic. It
checks that a tap and a jittery tap click; that a vertical drag scrolls by the
distance moved after the slop without clicking; clamping and immediate reversal
at both ends; that a fling starts above 0.3 density-independent pixels per
millisecond at density 1 but not at density 2; that neither a fast drag that
rests before lifting nor a slow drag released at once flings; that horizontal
motion and a sideways-only list are left to RmlUi; that a draggable handle
starts RmlUi's drag; that lifting the finger clears hover; that a real mouse
(any `which` other than `SDL_TOUCH_MOUSEID`), its motion during a touch press,
and a non-left touch button do not scroll; that losing mouse capture ends a
scroll for good; and that a list removed mid-gesture is not touched again.

`frontend_screen_keyboard` runs RmlUi through patch 0071's
`ScreenKeyboardSystemInterface`, the wrapper `ui_state.cpp` installs. Focusing a
real text field must queue a request to show the keyboard at a caret inside the
field, leaving it must queue a hide, each request must be taken once, and a show
then hide before the main thread runs must collapse into the hide. It then
drives `apply_screen_keyboard`, the decision behind
`recompui::apply_screen_keyboard_request`, with recorded SDL calls: nothing is
called without a screen keyboard, a show sets the caret and starts text input
unless the keyboard is already shown, and a hide stops it. A request recorded on
another thread must reach the taker.

Neither test runs SDL, the renderer or a device. The dispatch call inside
`ui_state.cpp`, its shutdown reset and the `aero::menu::update()` call are
compiled in CI but not executed by a test.

~~~text
cmake --build build --target test_frontend_touch_scroll test_frontend_screen_keyboard
ctest --test-dir build -R "^frontend_(touch_scroll|screen_keyboard)$" --output-on-failure
~~~

`car_lod` compares the live entries with the recompiled ROM bodies using
synthetic car and camera data. It checks original and forced distance
boundaries, retained near/angular rejection, camera changes, model rebuilding
on live toggles, all ten craft IDs and the mode-5 animated-transform override.
`frontend_settings` checks the Graphics
option's Apply/Discard, persistence and environment override. For visual
acceptance, compare moving cars around the original LOD/cutoff distances in
RT64, including split screen, and measure performance with all racers visible.

`racer_shadow_depth` uses a synthetic task display list to verify the exact
shadow setup match, fail-closed behavior, task-relative bounds, repeated
course/shadow passes in one root list, and preservation of a HUD pass that
reuses the shadow render mode.

`racer_shadow_pipeline` and `racer_shadow_pipeline_jp` draw a synthetic eight-car
race through the recovered layer, node, material, and shadow functions, then run
the shadow correction on the list they emit. They check that every shadow gets a
decal depth test in one and two viewports. The render-mode table holds the words
documented for the USA capture, so the tests do not verify the ROM's own table;
use `AERO_SHADOW_TRACE` in a real race for that.

`shutdown_contract` links the dependency's real shutdown coordinator and
checks the coordinated game-thread shutdown contract: `request()` publishes the
flag and releases every registered guest thread exactly once, a second request
is idempotent, a guest thread registered after the request is released at once,
`join_threads()` reports the guest threads that are still running, and
unregistering an unknown token does not corrupt the count. It needs no ROM, no
renderer, and no SDL. The contract itself is described in
[docs/reference/runtime.md](reference/runtime.md#failure-and-shutdown).

`main_thread_event_wait` links the dependency's real main-thread wait
implementation. It checks that an undisturbed wait reaches its deadline, that a
wake published before the wait is consumed once, and that a concurrent wake
arrives promptly. `runtime_idle_waits` reapplies the ordered dependency patches
in a temporary checkout and runs the patched main loop and graphics thread
against that same wait and a queue that counts empty wakes. It fails if either
thread polls while idle, if the main loop replays deadlines it missed, if
starting or quitting a game does not wake it, or if shutdown leaves the graphics
thread asleep or tears the renderer down before the main loop has finished.

The CTest wrappers use these skip behaviors:

- audio_intro_playback, haptics_race_e2e, turbo_boost_e2e, audio_task_crash,
  savestate_roundtrip, and savestate_hotkey use return code 77 when their ROM,
  executable or host requirement is absent, so CTest reports them as skipped.
- play_logging_quiet has no automatic no-GPU skip. It needs both its RT64 leg
  and its headless leg to reach their expected log markers.
- coordinated_shutdown has no automatic skip either: it needs the ROM and the
  executable, but no graphics device, because it runs on the headless path.
- window_close_shutdown uses return code 77 when no interactive SDL window or
  graphics device is available. It posts the real window-close message and
  requires the process to reach the boot summary with exit status zero.
- vi_special_features has no automatic no-GPU skip. It runs 1800 VIs with
  isolated portable storage and checks the live VI control word during startup
  and a race. Run it directly with
  `python -B tests/test_vi_features.py --exe build/aerogauge_modern.exe --repo .`
  (omit `.exe` on Linux). A software-renderer run cannot validate this path.

## Graphics acceptance

Use a dual-region Release build and the player RT64 renderer. Start every
desktop run in a fresh [isolated data directory](configuration.md) with an explicit
ROM path. On Android use a dedicated test install or profile and import the
matching ROM through the launcher. Keep mods, texture replacements, assists and
overlays off for the baseline. Record the commit and dependency pins, ROM
region/hash, route and craft, actual backend, OS, GPU and driver, output size,
window mode, selected display and refresh mode, and the saved graphics settings.
For Linux also record the compositor and X11/Wayland session. For Android
record the phone model and whether the Vulkan driver is system or imported.

### Visual route

1. Start from the cold process. Capture the boot logo, title and course-select
   menu. Start a single-player race on Canyon Rush with the first craft. Capture
   the flyover or race intro, countdown, and a race frame with the HUD active.
   Finish the race to inspect the results, then return to course select and
   launch Bikini Island. Capture the tunnel approach, inside and exit. Check
   whether walls occlude cars and shadows and whether the player's shadow remains
   on the road. Keep the same route, craft and camera when comparing runs.
2. Compare a 4:3 baseline with 16:9 and an ultrawide window. On desktop,
   1200×900, 1600×900 and 2100×900 are exact examples. Keep
   `ar_option=Expand` and test Original, Clamp16x9 and Full HUD placement at
   ultrawide to distinguish their anchors. Inspect image proportions, menu
   centering, pillarboxes or scissor seams, HUD and needle alignment, and the
   readability of central messages. Record the actual client size if the window
   manager adjusts it.
3. Repeat the Canyon Rush intro and the Bikini Island tunnel in two-player
   split-screen with two mapped inputs. Observe both viewports and the divider
   for clipping or cross-view HUD, fog, or geometry leakage. Check the first
   race start in both supported regions before expanding the scene list.
4. On a representative wide configuration, compare Track visibility Extended
   and Whole circuit, and Full detail on distant craft off/on with the same
   track setting. Look for missing or fighting surfaces at zone boundaries,
   and compare distant car detail. For an original-visibility control also set
   Track visibility to Original. Leave the enhancement comparison unchecked when the
   captured scene did not reach the relevant distance or boundary.

Use one timestamped screenshot or a short clip per checkpoint. For
repeatable desktop captures of boot, a race intro and a stationary race, use
`AERO_INPUT_PULSE=1000:120:12:20:3`, `AERO_WARP=1:1` and
`AERO_MODERN_MAX_VIS=2580`. Change the warp to `2:1` for a Bikini Island race
start. The warp bypasses the normal course menu and uses single-player. Use the
manual route for menu, split-screen, tunnel traversal and results evidence.
`AERO_INPUT_SCRIPT` can drive that route without guest-state injection. The
December 2026 split-screen check used this state sequence: tap START through
the title, tap B on the first machine-select screen, move down three times in
the mode menu, then confirm with controller 1 and confirm Player 2's machine
with controller 2 (`1500@1:8000`). The December 2026 sequence was:

~~~text
AERO_INPUT_SCRIPT=280:1000,286:0,350:1000,356:0,470:1000,476:0,800:4000,806:0,930:0400:0:-80,938:0,990:0400:0:-80,998:0,1050:0400:0:-80,1058:0,1150:8000,1156:0,1350:8000,1356:0,1500@1:8000,1506@1:0,1700:8000,1706:0,1900:8000,1906:0,2100:8000,2106:0
~~~

Adjust the VI timings if boot or menu timing changes.

On Windows with a recent FFmpeg build, this example captures one frame from
the game window while it is open. Keep a single AeroGauge test window running.

~~~powershell
ffmpeg -f lavfi -i 'gfxcapture=window_title=^AeroGauge$:capture_cursor=0,hwdownload,format=bgra' `
  -frames:v 1 -update 1 checkpoint.png
~~~

### Deterministic game scenarios

Use the automation harness when a check needs the same controller-one input on
every run. The trace parser, playback and recording state machine, result-file
writer, scenario validator, and static integration contracts are host tests or
ordinary Python tests. The ROM-backed smoke scenario is:

~~~text
python -B tools/run_game_scenario.py scenarios/race-warp-smoke.json
~~~

The scenario uses `AERO_WARP=1:1`, the checked-in neutral input trace in
`recordings/race-warp-smoke.jsonl`, a 1500-VI bound, and an isolated Controller
Pak and user-configuration directory. It passes only if the native process and
result agree on exit status, the warp is consumed for Canyon Rush, the full
input trace is consumed, the race scene is reached, and at least one framebuffer
swap is observed. Evidence remains under `artifacts/game-scenarios/` whether the
run passes or fails.

Do not treat this smoke scenario as proof of vehicle control or race completion.
Its input is deliberately neutral; it proves the automation path and race warp.
Record a separate trace when a test needs meaningful driving input. See
[the automation harness](automation-harness.md) for the trace schema, result
schema, runner artifacts, and current limits.

### Frame pacing

Start with 16:9 and Clamp16x9 and keep all other settings fixed while comparing
Original, Manual (60 FPS at 120 Hz) and Display presentation. Record the first
10 seconds of rendering after process launch and a separate stable race
interval once the guest finishes the countdown. State whether driver caches
were already populated. Repeat with fixed refresh and VRR where available
and verify which mode was active. For mixed refresh, run on each display and
repeat after moving the window between displays. Include each monitor's mode,
the window location and its RT64 target rate.

On Windows, run the [PresentMon console executable](https://github.com/GameTechDev/PresentMon/releases)
and the game through [the capture harness](../tests/measure_graphics_pacing.py).
Save a graphics.json preset outside the output directory, set
`api_option` to `D3D12`, `ar_option` to `Expand`, `hr_option` to
`Clamp16x9` and use a 1600×900 window. Create one preset per presentation
mode using `rr_option` and `rr_manual_value` from
[Configuration](configuration.md#graphicsjson).

~~~powershell
python -B tests/measure_graphics_pacing.py --presentmon ./PresentMon-2.6.0-x64.exe `
  --exe build/aerogauge_modern.exe --rom 'AeroGauge (USA).z64' `
  --settings ./display.json --output build/graphics-acceptance/us-display-1
~~~

The output directory must be new. The harness runs the Canyon Rush warp
with neutral race input and saves the settings, timestamped game log,
PresentMon CSV and JSON summary. Re-run in a new directory for each sample.
The report uses the game's dominant displayed swapchain and includes separate
present-call and displayed-frame interval distributions. Warm samples start
at least 15 seconds after the first present and are bracketed by two or more
logged guest framebuffer swaps in the settled race. The harness uses QPC for
both streams and timestamps guest events when it reads stderr. Leave video
capture off during timing runs. If the race settles too late to sample,
repeat with a larger VI limit such as `--max-vis 3600`.

An interval contributes only when both endpoints fall inside the sample
window. A window with zero valid display intervals has null display
percentiles. Present-call timing and dropped counts can still be available.

The harness also reports process CPU time, startup milestones, audio
rebuffers and RT64 worker backlog. `--affinity` starts the game suspended
and applies a hexadecimal affinity mask before it runs, so RT64 sizes its
worker pools for that many logical CPUs. `--workers` sets
`AERO_RT64_WORKERS`. `--driver-cache` gives NVIDIA's OpenGL/Vulkan driver
an empty pipeline cache directory for a cold Vulkan start without touching
the user's cache; Direct3D 12 driver caches have no such override.
`api_option` may be `D3D12` or `Vulkan`. The worker-budget matrix from
[Performance](performance.md#renderer-worker-budget-issue-82) repeats these
captures across backends, masks and budgets:

~~~powershell
python -B tests/measure_worker_budget.py --presentmon ./PresentMon-2.6.1-x64.exe `
  --exe build/aerogauge_modern.exe --rom 'AeroGauge (USA).z64' `
  --settings-dir ./settings --output build/worker-budget/warm `
  --affinities 5 55 --workers auto 1,1,1 0,4,0 --repeats 3
~~~

The settings directory holds `D3D12.json` and `Vulkan.json`. On a CPU whose
SMT siblings are adjacent logical processors, mask 5 selects two physical
cores and mask 55 selects four. Add `--cold` for an empty Vulkan driver
cache per run. A capture that PresentMon had to stop stops its uniquely
named ETW session as well; if an older capture left one running, list it with
`logman query -ets` and stop it with `logman stop <name> -ets`.

On native Linux use Vulkan and a physical display. For example, set a writable
`output_folder` in [MangoHud](https://github.com/flightlessmango/MangoHud),
enable frame logging with `log_interval=0` and use `autostart_log` or the
logging hotkey to mark the same windows. Run with
`AERO_HARNESS_LOG=1` and redirect stderr to a file for the guest probes.
MangoHud's frame times are app-side data. Collect game-surface presentation
feedback from the compositor or a high-speed recording of the physical
display when checking displayed intervals.

On physical Android, export game diagnostics from the launcher and use
SurfaceFlinger timing for the game surface, where the device exposes it.
Find it with `adb shell dumpsys SurfaceFlinger --list`. A compositor trace
must resolve the game layer to establish game presentation cadence. For
devices that lack usable game-layer timings, use a high-speed recording of
the display with the in-game race timer visible. Record timer progress
against wall time if the guest swap probe is unavailable. Perfetto documents
its [FrameTimeline limits on SurfaceView](https://perfetto.dev/docs/data-sources/frametimeline).

For each interval report sample count, p50, p95, p99, maximum interval and
dropped or missed presents when available. Document the timing source and
which events it measures. Compare warm guest VI and framebuffer-swap deltas
against elapsed time alongside presentation, and verify race-clock progress
on the manual route. An uneventful steady-state capture covers only its
recorded scene, settings and driver. Record skipped cases in the
[graphics acceptance summary](graphics-acceptance.md).

## Performance and lighting tools

For Windows CPU measurements, use the optional
[performance harness](../tests/measure_performance.ps1) with an independently
built baseline Release executable. It needs the USA ROM and a D3D12 device;
see [the audit](performance.md) for the command, scenario and measured limits.
It is a measurement tool, not a pass/fail claim about FPS or low-end hardware.

The built executable also has a no-ROM lighting self-test. It fails when
enhanced craft lighting does not add contrast and colour:

~~~bash
AERO_LIGHTING_SELFTEST=1 ./build/aerogauge_modern
~~~

On PowerShell:

~~~powershell
$env:AERO_LIGHTING_SELFTEST = "1"
.\build\aerogauge_modern.exe
Remove-Item Env:AERO_LIGHTING_SELFTEST
~~~

## ROM-backed checks

Desktop ROM startup acceptance should use an isolated data directory and
record the OS and picker backend. With no conventional filename or cached
ROM, select an arbitrarily named supported ROM; reject a short file, wrong
game/revision and corrupt dump, retry, and cancel. Repeat with `.z64`, `.n64`
and `.v64` input, then remove the external source and relaunch using the cached
copy. Check both regions in a dual-region build, local-ROM precedence over a
cached other region, and USA-only rejection of Japan. Launch from another
directory with only an executable-adjacent conventional ROM to check that
fallback, then confirm a working-directory ROM still wins. An explicit invalid
path must fail without fallback; a headless run must never show a dialog. Check
a read-only or full import directory fails before gameplay. The dependency-free
`rom_startup` test checks policy only, not physical dialogs or runtime hashing.

Run the real startup/cache regression with a supported executable and ROM:

~~~text
python -B tests/test_rom_startup_e2e.py --exe build/aerogauge_modern.exe --usa "AeroGauge (USA).z64"
~~~

On Linux omit `.exe`. Add `--japan "AeroGauge (Japan) (Rev A).z64"` with a
dual-region executable to check regional cache/local precedence. The script
uses temporary isolated data directories, headless execution, and dummy host audio;
it covers all three USA byte orders through positional, `--rom`, and `--game`
input, both `--data` and `RECOMPLAUNCHER_DATA`, rejected sizes and hashes,
cached launch after removing the source, explicit-path failure despite a valid
cache, and a cache destination that cannot be written as a file. It does not validate
the physical picker, graphics, or an Android device.

For USA-only acceptance, build without Japanese generated code and pass
`--unsupported-japan "AeroGauge (Japan) (Rev A).z64"` instead of `--japan`.
That checks an explicit Japanese import fails without replacing the USA cache,
and a local Japanese filename is ignored while cached USA startup still works.
Compile the actual `src/main.cpp` in both configurations: the policy-only host
test cannot detect an unguarded reference to a Japanese-only global.

The full desktop build also provides `test_rom_picker`. Run
`ctest --test-dir build -R "^rom_picker_" --output-on-failure` to exercise the
real startup adapter with scripted native dialogs. The initialization and open
failure checks require the error on stderr as well as correct failure and
cleanup behavior. The other checks cover Quit before opening the picker, a
cancelled picker, a Unicode selection that imports successfully, an invalid
selection followed by Quit, executable-directory fallback, and
working-directory precedence; native dialogs and runtime calls are fixtures in
these tests.

`cheats_us` and `cheats_jp` execute the shipped car update and standings
functions with the production cheat code. `frontend_settings` and its Japanese
variant cover immediate toggles and session-only storage. See
[Cheats](cheats.md#verification) for the contracts and interactive checks.

The normal ROM-backed smoke command is:

~~~bash
AERO_HEADLESS=1 AERO_MODERN_MAX_VIS=120 ./build/aerogauge_modern
~~~

That command uses the bounded exit: it stops the harness after a VI budget and
ends the process without unwinding the guest threads. To exercise the
coordinated shutdown instead, request the quit and give the guest threads time
to stop:

~~~bash
AERO_HEADLESS=1 AERO_MODERN_MAX_VIS=100000 AERO_QUIT_AFTER_MS=4000 ./build/aerogauge_modern
~~~

The expected evidence is `[shutdown] guest threads joined` followed by the boot
summary, with a zero exit status and no crash report. A `NATIVE CRASH` banner
is a failure: the coordinated shutdown must not leave a guest thread registered
in a guest message queue, because a later send would resume a thread whose
context has already been released. The same command in a windowed run
exercises the RT64 renderer, the SDL window, and the audio device on the way
out. The same run with a deliberately short `AERO_SHUTDOWN_JOIN_MS` must fall
back to the bounded exit instead of releasing RDRAM under a live guest thread;
the log then reports the guest threads that did not stop.

Useful longer checks are already wrapped by CTest or the scripts in tests:

- test_audio_task_crash.ps1 runs a headless race with generated aspMain audio
  and checks for the old RSP crash signature.
- test_savestate_roundtrip.ps1 saves a settled race in one run and loads it
  over a warped race in another run.
- test_savestate_hotkey.ps1 checks the real SDL F7 path on an interactive
  Windows desktop.
- test_haptics_e2e.ps1 uses gdb to confirm collision and Turbo reach the
  haptic seam.
- test_turbo_boost_e2e.ps1 checks enabled and disabled real-ROM input paths.
- test_audio_intro.ps1 runs the intro and attract sequence with a real audio
  device.
- test_play_logging_quiet.ps1 runs both RT64 and headless renderer legs.
- test_coordinated_shutdown.ps1 requests the coordinated quit in a real run and
  checks that every guest thread was joined and that no crash was reported.
- test_window_close_shutdown.ps1 posts the real window-close message in a
  windowed RT64 run. It covers renderer queue teardown, the SDL window, and
  audio/device teardown that the headless coordinated-shutdown path cannot reach.

CTest registers the save-state scripts on Windows. To run them directly from the
repository root:

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_savestate_roundtrip.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_savestate_hotkey.ps1
~~~

The scripts create temporary logs and save-state files. They clean up their
own test files, but keep a failure log path in their error message.

## What a regression test should prove

Choose the smallest test that can fail for the bug:

- pure math or classification: add a host test;
- a guest-memory contract: use synthetic RDRAM and a focused seam test;
- a ROM function or display-list boundary: add a ROM-backed test and record
  the exact ROM identity;
- a renderer or audio device interaction: add a bounded end-to-end test with
  an explicit device prerequisite; and
- a user workflow: add a scripted launch or manual acceptance checklist.

The test must state its expected and actual behavior, thread assumptions,
generated inputs, and skip conditions. A screenshot alone is evidence, not a
repeatable test.

## Shared renderer and platform regressions

The desktop CTest `renderer_platform_regressions` runs the imported renderer
fixtures and AeroGauge integration checks. With initialized submodules and
GCC/G++ on PATH, run the suite without a ROM or GPU:

~~~text
python -B -m unittest tests.test_android_resolution_limit tests.test_rt64_frame_matching tests.test_rt64_queue_barrier tests.test_rt64_worker_budget tests.test_rt64_worker_thread_lifecycle tests.test_thread_exit_order tests.test_vulkan_swapchain tests.test_vulkan_mapped_memory tests.test_vulkan_clear_bounds tests.test_vulkan_scissor_bounds tests.test_vulkan_descriptor_pool tests.test_android_presentation_lifecycle tests.test_android_sdl_surface tests.test_frontend_event_batch tests.test_android_activity_lifecycle
~~~

The lifecycle subset is a required contract when dependency patches, thread
ownership, Android pause handling, or frontend event dispatch change. Use the
runner directly; it fails if a submodule or compiler prerequisite is missing,
rather than allowing a green result composed of skips:

~~~text
python -B tests/run_required_unittests.py tests.test_android_activity_lifecycle tests.test_android_presentation_lifecycle tests.test_frontend_event_batch tests.test_rt64_queue_barrier tests.test_rt64_shutdown_order tests.test_rt64_worker_thread_lifecycle tests.test_runtime_idle_waits
~~~

Fixtures replay the Android patch manifest against pinned dependency files in
temporary directories. They execute production matching, scale selection,
worker-count selection, worker-thread start and stop handshakes, MinGW `thread_local` destructor order, queue waits, Vulkan cache/WSI boundaries and runtime timers against recording
host APIs. SDL callback tests require the pinned source under
build-android/deps/SDL (prepared by scripts/build_android.py). Missing
submodules or compilers are reported as skips in an exploratory unittest run,
and are failures in the required-contract runner or continuous integration.

The CTest `audio_locking` compiles the real sink with gated device operations.
It holds open, conversion and close while checking AI feedback and lifecycle
publication can still finish. The Android lifecycle fixture requires both store
barriers to finish within the pause callback, outside the lifecycle mutex,
before SDL can park until resume. It also checks that suspension clears playback,
rejects stale converted PCM and permits new PCM after resume. Existing
`audio_playback_buffering` and `audio_gain` retain prebuffer, feedback, gain
and guest-buffer coverage:

~~~text
cmake --build build --target test_audio_locking test_audio_playback test_audio_gain test_frontend_settings
ctest --test-dir build -R "audio_locking|audio_playback_buffering|audio_gain|frontend_settings|renderer_platform_regressions" --output-on-failure
~~~

Android still needs device acceptance: Home/resume, screen lock, repeated
surface replacement, rotation, controller connect/disconnect, Menu with held
touch input, manual resolution and Auto at 30/60/120 Hz. Record driver/device
and compare the same race before and after. Host fixtures and a successful APK
build do not establish visual parity or a mobile frame-time gain.
