# Debugging

A useful investigation has a fixed ROM, a fixed build, a short reproduction,
captured logs, and a statement of what would disprove the current idea. Do not
turn a plausible explanation into a project rule until a test or measurement
supports it.

## First checks

Run from the repository root:

~~~bash
AERO_HEADLESS=1 AERO_MODERN_MAX_VIS=120 ./build/aerogauge_modern 2> boot.log
~~~

On Windows, use the executable with the same environment variables in
PowerShell:

~~~powershell
$env:AERO_HEADLESS = "1"
$env:AERO_MODERN_MAX_VIS = "120"
.\build\aerogauge_modern.exe 2> boot.log
Remove-Item Env:AERO_HEADLESS, Env:AERO_MODERN_MAX_VIS
~~~

Check the log for:

- ROM validation;
- the first VI retrace;
- game-thread creation;
- the first graphics task;
- scene transitions; and
- a zero exit status at the requested VI limit.

If the first VI never arrives, the problem is in startup, runtime scheduling,
input, or the ROM boundary. If the first VI arrives but scene progress stops,
use the scene lines and input probes before changing the renderer.

## Logs

The Windows executable is a GUI-subsystem program: a launch from Explorer does
not open a console window. Diagnostics therefore go to a per-session log file
first, and the console is opt-in.

Each record looks like this:

~~~
[2026-10-26 18:33:38] [info] [rom] validated USA
~~~

The fields are the timestamp, the level, and the source tag.

### Where the records go

| Destination | Path | Contents |
| --- | --- | --- |
| Session log | `%LOCALAPPDATA%/AeroGaugeRecomp/logs/aerogauge-<timestamp>-<pid>.log` | Every record at `info` and above, plus anything more verbose that was requested |
| Crash report | `%LOCALAPPDATA%/AeroGaugeRecomp/crashes/crash-<timestamp>-<pid>.txt` | Written only when the process actually crashes |

On Linux the same two folders live under `$XDG_CONFIG_HOME/AeroGaugeRecomp`
(or `~/.config/AeroGaugeRecomp`). `AERO_LOG_DIR` overrides both locations.
The ten newest session logs are kept; older ones are removed.

A run started from a terminal still writes to that terminal, so the existing
`2> boot.log` capture keeps working. A run started from Explorer writes only
to the session log.

### Console and verbosity

| Switch | Effect |
| --- | --- |
| `--console` | Attach to the parent console, or allocate one. Use it when launching from Explorer and you want to see the output live |
| `--log-level=error\|warn\|info\|debug\|trace` | Console verbosity. The default is `info` |
| `--verbose` | Same as `--log-level=debug` |

The console honours the requested level exactly. The session log keeps `info`
and above even when the console is narrowed with `--log-level=error`, because
the file is the channel a player sends with a bug report. Debug and trace
records stay out of the file unless they are asked for.

`AERO_HARNESS_LOG=1` is an alias for `--verbose`.

### Graphics details and slow rendering

Every RT64 session logs the graphics settings and the GPU name and driver
version at startup. The settings are logged again when a renderer setting such
as resolution, anti-aliasing or frame rate changes during play. Changing only
draw_distance_scale, full_track or force_full_lod does not add a line.

When a race ends, or the game quits during one, a `[pace]` line sums it up:

~~~text
[pace] race: 2850 game frames, 14 late (0.5%), longest 50 ms | display lists over one refresh: 3, longest 21.4 ms | display 144 Hz
~~~

The game draws a frame every two N64 refreshes (33 ms). A late one took longer.
Time spent paused is left out. Late frames without slow display lists point
away from RT64's display list processing. If few frames are late but motion is
uneven, capture displayed-frame intervals as described in
[Testing](testing.md#frame-pacing); this line does not measure presentation.

When display lists took over one refresh, up to six of the slowest follow:

~~~text
[pace] slow display list at 12.4 s: 36.0 ms | waited for GPU 24.1, textures 6.3, render queue 0.0 | other 5.6
~~~

The time counts from the start of the race, without pauses. "Other" is mostly
CPU work.

If the game draws fewer than 10 frames per second over about 10 seconds, the
log gets a `[render]` warning. It repeats at most once a minute while the
slowdown lasts, and one line records the recovery.

The warning names a likely stall and prints the times behind it:

| Likely stall | What was measured |
| --- | --- |
| presenting frames to the window | Frames are far apart, but display list and render times are short |
| GPU rendering | Render time fills most of the frame, and most of it is GPU time |
| render thread | Render time fills most of the frame, but GPU time is short |
| display list processing on the CPU | Reading the game's display list fills most of the frame |
| screen update | The graphics thread spends most of its time in screen updates |
| outside the renderer | The graphics thread is mostly waiting for the game |
| no frames completed | No frame finished in the period; the graphics thread's current step is shown |

The stall is an estimate from recent averages. Display list CPU time is per
display list, and a frame can contain several. Render and GPU times are read
while RT64 may be updating them, so a bad sample can change both the printed
times and the likely stall. The frame count that triggers the warning is not
affected. To check a presentation or GPU
result on Windows, compare the same scene with **Settings > Graphics >
Graphics API** set to Direct3D 12 and to Vulkan, restarting after each change.

### Focused probes

These switches add focused evidence:

| Setting | What it shows |
| --- | --- |
| AERO_HARNESS_LOG=1 | Low-rate VI and graphics-thread health lines, including RT64 shader and texture worker backlog |
| AERO_FRAME_LOG=logs/frame.log | Slow graphics calls and VI timing gaps; VI lines go to logs/frame.log.vi |
| AERO_AUDIO_STATS=1 | Audio device, buffering, and rebuffer information |
| AERO_AUDIO_RMS=1 | Non-zero PCM activity over time |
| AERO_CRASH_SYMBOLS=path | An explicit symbol-table search path |
| LAMBO_THREAD_TRACE=1 | Runtime thread-message trace from local patch 0001 |
| RT64_MATCH_DEBUG=1 or 2 | Interpolation matching diagnostics from local patch 0006 |

Create the logs directory first. These probes are intentionally quiet by
default because synchronous console output can affect timing.

The crash handler prints a guest PC, a native backtrace when available, and a
recent trace ring. It writes that report to the crash file above, and also to
the console when a console exists. Keep the complete output. A symbol table
beside the executable gives names for generated functions; AERO_CRASH_SYMBOLS
can point to another copy of aerogauge.syms.toml.

To test the crash-report path without waiting for a real fault:

~~~powershell
$env:AERO_CRASH_TEST = "debug crash test"
.\build\aerogauge_modern.exe
Remove-Item Env:AERO_CRASH_TEST
~~~

Use this only on a test run. It deliberately terminates the process.

## Desktop graphics and driver triage

Use the [graphics acceptance route](testing.md#graphics-acceptance) to record
one failing case and one control on the same device. Keep the ROM, settings
and scene fixed while changing the variable under investigation.

| Observed symptom | Evidence to collect |
| --- | --- |
| Window fails to open or render | Record the requested API, the RT64 initialization result and the GPU/driver. A headless fallback in the log leaves desktop presentation untested. |
| Stutter or uneven motion | Record displayed-frame and present-call intervals with the guest VI/swap counts. Repeat the same race segment under Original, Manual and Display, and confirm the selected display and refresh mode. |
| HUD clips or road, car or shadow geometry disappears | Capture the same checkpoint at 4:3 and the failing aspect/HUD mode. Change Track visibility and Full detail on distant craft individually. A location-specific failure that repeats across drivers gives a starting point for inspecting the game display list. |
| Failure seen only on one driver or monitor | Repeat the same capture on another available driver or display and record both outcomes. Include window mode, refresh rates and presentation mode. |

See the [desktop comparison](graphics-acceptance.md#desktop-gpudriver-results)
for observed outcomes and any measured workarounds.

## Reaching a useful game state

The developer warp uses the game's own race setup after the request is
accepted:

~~~bash
AERO_HEADLESS=1 AERO_WARP=1:1 AERO_MODERN_MAX_VIS=2600 ./build/aerogauge_modern
~~~

The first number is the track, from 1 to 6. The optional second number is the
craft, from 1 to 10. Ctrl+Shift+1 through Ctrl+Shift+6 do the same thing in a
windowed run. The chord needs both modifiers, so a stray function-key press
cannot start a race, and the function keys stay free for the RT64 developer
tools (`developer_mode` in graphics.json) and for player bindings. A warp
prints a `[warp]` line to stderr when it lands.

For a scheduled warp:

~~~bash
AERO_WARP_AT=1200:1:1 ./build/aerogauge_modern
~~~

The first field is a VI count. The warp request crosses from the SDL/VI side
to the game thread and is accepted only at a safe scene boundary.

For scripted input, use AERO_MODERN_INPUT for held N64 button bits and
AERO_INPUT_PULSE for repeated button edges. The exact formats are in
[Configuration](configuration.md). Keep a copy of the command and the
resulting stderr in the issue or pull request.

## Native debugger

The source build includes debug information for the port and generated
functions. A basic interactive run is:

~~~powershell
gdb.exe --args build\aerogauge_modern.exe "AeroGauge (USA).z64"
(gdb) run
(gdb) bt
~~~

On Linux, replace gdb.exe with gdb and use the Linux executable. The crash
handler and GDB answer different questions: the handler maps a guest PC and
keeps a recent event ring; GDB shows the native call stack and live variables.

The crash handler is a last-resort diagnostic boundary. It reports the native
fault, maps a generated native program counter back to a guest address when
symbols are available, and prints the recent trace ring. It does not allocate
complex runtime state, flush deferred settings, or attempt to resume a crashed
game thread. A symbol lookup returns no name below the first symbol, inside a
gap, or beyond the final symbol rather than inventing a nearest match.

The tracked debugger scripts are:

- tests/haptics_watch.gdb, used by test_haptics_e2e.ps1;
- tests/turbo_boost_watch.gdb, used by test_turbo_boost_e2e.ps1; and
- tests/savestate scripts, which start the executable and inspect its logs.

Use the wrapper tests when possible. They set the environment and clean up
their temporary files. Do not depend on an untracked debugger file.

## Display-list and framebuffer captures

Use AERO_HEADLESS=1 to run the software renderer without a graphics device.
The renderer can inspect or capture the game's real display list:

~~~powershell
$env:AERO_HEADLESS = "1"
$env:AERO_DL_GEOMSET = "30"
$env:AERO_MODERN_MAX_VIS = "900"
.\build\aerogauge_modern.exe 2> geom.log
Remove-Item Env:AERO_HEADLESS, Env:AERO_DL_GEOMSET, Env:AERO_MODERN_MAX_VIS
~~~

Other capture switches are listed in
[Configuration](configuration.md). They may write BMP, text, or RDRAM dump
files to the current directory. Treat those files as temporary and never
commit ROM or guest-memory dumps.

Some older probes use a game-state sentinel that is not mapped in the current
port. A state-based trigger can therefore remain inactive. Use a send count
trigger where the probe supports one, or first add the missing state mapping to
the ROM reference and a focused test. Do not silently change a threshold and
call the capture comparable.

When comparing a port capture with an emulator capture, record:

- ROM identity and hash;
- port commit and dependency gitlinks;
- renderer and graphics API;
- window size and aspect settings;
- exact VI or display-list trigger;
- input command;
- output files; and
- the difference that the experiment is meant to explain.

## Save-state debugging

F7 writes a developer snapshot and F8 loads it. Automatic runs use
AERO_STATE_SAVE and AERO_STATE_LOAD. A snapshot is the low 8 MiB guest-memory
image plus a small header. It does not contain native stacks or in-flight
background work.

The current file format is deliberately local to this debug feature. Its
32-byte host-endian header contains:

| Field | Meaning |
| --- | --- |
| magic | `AEROSTAT` |
| version | 2 |
| RDRAM size | 0x800000 |
| scene | Captured current-scene word, informational only |
| region | 0 for USA, 1 for Japan Rev A |
| osGetTime sample | Save-process clock sample used to rebase RAM-resident time anchors |

Magic, version, size, region, and payload length are validated in a scratch
buffer before any live RDRAM is replaced. The write path publishes through a
temporary file and rename. Windows cannot rename over an existing file, so
only after the first rename fails does the port remove the old file and retry;
if publication still fails, the complete temporary snapshot is retained rather
than destroying both copies.

After a restore, ultramodern repoints guest `OSThread.context` fields to this
process's live native thread contexts. That repair covers threads created in
both processes during boot. It cannot invent a native thread that exists only
in the snapshot, which is one reason the feature is limited to settled scenes.
The runtime clock is process-local, so the race timekeeper anchor at USA
`0x8016C4F0` (Japan Rev A `0x801694F0`) is rebased by the save/load clock
difference.

Only save or load after the scene has been stable for the required settle
window. A mid-load or live-renderer load can race native readers. The
windowed-restore failure is tracked by the
[save-state issue](https://github.com/alondero/aerogauge-recomp/issues/22).
Use the headless round-trip script while investigating the state format.

Course section lists are cached in the snapshot. The game refreshes them when
its section-transition check succeeds, rather than on every stationary frame.
When comparing section-registration changes, cross a section boundary or force
that check to rebuild the lists in a temporary diagnostic copy of the state.
Changing a visibility setting alone can otherwise leave the saved synthetic
section lists on screen and invalidate the comparison.

## Unresolved findings

Open a regular issue for a ROM, guest-memory, runtime, or renderer question
that is not yet confirmed. Keep the fixed inputs, observation, hypothesis,
falsifying check, and remaining uncertainty in the issue body.

When the answer is confirmed, move the lasting rule into a focused test or
stable reference page. Close the issue. Do not create a dated document just to
record that a check was not run.
