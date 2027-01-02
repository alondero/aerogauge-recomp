# Lower-end hardware performance audit

The October 2026 audit starts from abbaf4d and the pinned runtime, RT64 and
frontend dependencies. The ordering weighs expected benefit, direct source
evidence, implementation risk and how readily a change can be validated.
It is a prioritised source audit, not a claim that a profiler measured every
entry. GPU-bound and CPU-bound systems can need different priorities.

| Rank | Opportunity | Important work and expected benefit | Status |
| --- | --- | --- | --- |
| 1 | Reduce rendering cost with a Low graphics quality choice | Stage native resolution, no MSAA, original presentation rate and standard colour precision; preserve Apply/Discard and unrelated settings. Reduces pixel work, interpolation and framebuffer storage. | Implemented; Graphics > Graphics quality > Low |
| 2 | Avoid redundant host input work | Limit the SDL bridge to 250 Hz instead of repeating profile lookup, event handling, controller maintenance and rumble every millisecond. Bound polling delay and avoid catch-up bursts. | Implemented; input_cadence regression |
| 3 | Bypass unchanged HUD processing | At effective 4:3, skip matrix scanning and the retag pass's scratch copy, rewrite and inserted commands. Re-evaluate live aspect each frame. | Implemented; hud_messages regression |
| 4 | Cull full-course geometry conservatively | Use verified visibility or conservative bounds between the original three zones and all-course submission; preserve scenery and transparent order in both regions and split screen. | [Issue #80](https://github.com/alondero/aerogauge-recomp/issues/80) |
| 5 | Remove idle millisecond wakeups | Implemented: runtime main/graphics loop timeouts now use event/deadline waits while preserving input, shutdown, VI and audio completion. System CPU/power measurement remains required. | [Issue #81](https://github.com/alondero/aerogauge-recomp/issues/81) |
| 6 | Budget renderer workers on low-core CPUs | Measure concurrent shader, ubershader and texture workers competing with game/audio threads; choose counts from evidence about overlapping work. | Measured; counts unchanged, `AERO_RT64_WORKERS` override, Vulkan startup abort fixed. See [Renderer worker budget](#renderer-worker-budget-issue-82) |
| 7 | Reuse compiled shaders and pipelines | Measure cold/warm driver caching first; persist remaining expensive compilation with correct backend/device/version/option invalidation. Target startup and first-lap stutter. | [Issue #83](https://github.com/alondero/aerogauge-recomp/issues/83) |
| 8 | Replace proven translated SDK hotspots | Profile first, then verify regional SDK math/memory identities and guest ABI. Native replacements need differential checks for endian, overlap and numerical behavior. | [Issue #84](https://github.com/alondero/aerogauge-recomp/issues/84) |
| 9 | Tune generated-code builds with PGO/selective LTO | Train on representative tracks and measure CPU/cache/code-size gains. Preserve CPU baselines, precise math and distinct patchable code-mod entry addresses. | [Issue #85](https://github.com/alondero/aerogauge-recomp/issues/85) |
| 10 | Bound replacement texture memory | RT64's minimum 512 MiB replacement pool and dedicated-VRAM estimate deserve testing on shared-memory GPUs. Balance peak memory against eviction/upload churn; affects optional packs. | [Issue #86](https://github.com/alondero/aerogauge-recomp/issues/86) |

## What the first changes establish

The cadence test feeds 1,000 callbacks spaced 1 ms apart and verifies exactly
250 event/input work opportunities, including immediate startup and a fresh
deadline after a long stall. This establishes a 75% reduction in those work
opportunities under that schedule, not a 75% reduction in total process CPU.
The runtime main loop now uses the same 4 ms deadline instead of a 1 ms poll,
and explicit lifecycle or shutdown events interrupt the wait. The graphics
thread blocks on its action queue until rendering, configuration, or shutdown
work arrives. Host polling may add up to 4 ms before the next runtime
callback; guest and VI rates do not change. These source-level and focused
checks do not replace a system CPU or power measurement.

The preset uses existing RT64 settings. At the default 900-pixel window height,
Auto chooses a 4x scale over the 240-line reference; native resolution has
approximately one sixteenth of those internal pixels at the same aspect.
Disabling MSAA and display-rate interpolation further reduces rendering work.
These are workload reductions, not measured frame-rate or power improvements;
full-course submission, shader compilation and other fixed costs still apply.
Original presentation follows detected guest rate, normally 30 Hz in a race.

The HUD regression executes the actual frame-end pass against synthetic guest
memory. It verifies byte-for-byte unchanged 4:3 commands and needle matrix,
then changes the effective aspect and checks that pinning resumes. Existing
central-message and overflow checks continue to exercise the widescreen path.

## Windowed measurements

The checked-in Windows harness ran the baseline abbaf4d Release binary and
the updated build on an AMD Ryzen 9 3900X with an NVIDIA RTX 3080, GCC 15.2.0
and D3D12. Each scenario ran twice with a separate isolated data directory, the USA
ROM (89ea0690f3e22201), a Canyon Rush warp, 30 seconds of warm-up and a
5-second sample. The harness required the live race before and throughout
sampling. All six runs rendered and reached their 2,700-VI exit normally.

| Scenario | Total process CPU, runs 1 / 2 (ms) | Main-thread CPU, runs 1 / 2 (ms) | Mean endpoint working set (MiB) |
| --- | --- | --- | --- |
| Baseline, default rendering | 6671.9 / 6343.8 | 218.8 / 296.9 | 328.6 |
| Updated, default rendering | 6359.4 / 6828.1 | 187.5 / 125.0 | 327.0 |
| Updated, Low power settings | 1062.5 / 1281.2 | 46.9 / 109.4 | 325.2 |

CPU time sums time on all cores, so it can exceed elapsed time. The samples
were approximately 5.02 to 5.06 seconds. With unchanged rendering settings,
mean main-thread CPU fell about 39%, while mean total process CPU rose about
1.3%; these short runs establish no overall CPU improvement at default quality.
With Low power selected, mean total process CPU was about 82% below baseline.
Memory remained similar. There is visible run-to-run variation, and two runs
on one high-end desktop do not establish a gain on integrated/mobile graphics
or every track. GPU time, FPS, power and physical input latency were not measured.

The rendering preset trades visual quality and interpolated presentation for
lower workload. Full-course geometry stayed enabled and draw distance remained
100 in all scenarios, so those enhancements did not cause the difference.
The menu's Low graphics quality now also sets Track visibility to Original;
that extra reduction is not part of these measurements.

## Reproducing and extending the measurements

Build Release and run the focused checks:

~~~text
cmake --build build --target aerogauge_modern test_frontend_settings test_hud_messages test_input_cadence test_input_scaling test_live_config
ctest --test-dir build -R "frontend_settings|hud_messages|input_cadence|input_stick_scaling|live_config_updates" --output-on-failure
~~~

On Windows, retain a baseline Release executable and its required DLLs and
assets, then run the same live-race measurement:

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/measure_performance.ps1 -BaselineExe '<baseline-release-exe>' -Repeats 2
~~~

`tests/measure_performance.ps1` writes JSON results, settings and stderr logs
under the ignored build/performance directory. Increase WarmupSeconds if the
race is not ready; the harness rejects such a sample. It reads the USA ROM
from RepoRoot and runs with isolated data directories to protect player saves.

Use isolated settings and saves, a fixed race/input scenario and warm-up
interval, and repeat before/after runs on the same machine. Record hardware,
OS, backend, compiler, ROM region/hash and dependency pins. Separate CPU time,
GPU time, peak memory, input latency and p95/p99 frame times; an average alone
can hide stutter. Headless runs exercise translated logic and audio but cannot
establish GPU gains or visual correctness on D3D12/Vulkan.

All seven follow-up issues include concrete source evidence, ownership,
acceptance cases and the measurements needed before claiming a gain. Runtime
and renderer changes require reproducible dependency patches and an upstream
comparison. Generated C/C++ and ROM data must remain outside commits.

## Renderer worker budget (issue #82)

RT64 starts three background pools in `Application::setup`. Specialized
(raster) shader compilers get half the logical CPUs at idle priority.
Ubershader pipeline threads get all but two, capped at eight pipelines; they
exit once the pipelines exist, and the first frame waits for them. Texture
stream threads get a quarter at low priority and only work for texture
packs. Each count has a floor of one. Two logical CPUs therefore get 1/1/1
and four get 2/2/1, so the automatic counts are already at their minimum on
the smallest CPUs. Thread priorities are a no-op on Linux, where the
"idle" compilers compete equally with game threads.

Patch 0063 lets the host choose each count, with zero keeping RT64's
formula. The port exposes it only as `AERO_RT64_WORKERS=raster,uber,texture`
for measurement, logs the created pools, and with `AERO_HARNESS_LOG=1` logs
the shader and texture queues once a second.

### Method

Measured on 7 December 2026 with an AMD Ryzen 9 3900X (12 cores, 24 logical),
NVIDIA RTX 3080, a 120 Hz display, Windows 11 Pro build 28120, GCC 15.2.0
MinGW-Builds posix-seh, and the USA ROM (XXH3-64 89ea0690f3e22201). Pins:
RT64 f0728a2, Plume 51b1ad4, N64ModernRuntime cdf5abb, RecompFrontend
b1a1477, plus this branch's patch series. Each run used an isolated data
directory, 1600x900 windowed Expand with the 16:9 HUD clamp, full track and
draw distance 100, the CANYON RUSH warp, and 3,600 guest vertical interrupts
(VIs). Process affinity masks 5 and 55 select two and four physical cores,
applied before the game's first instruction so RT64 sizes its pools for that
CPU. Budgets were automatic, 1,1,1 and 0,4,0 (four ubershader threads),
three interleaved repeats per cell on Direct3D 12 and Vulkan. Cold Vulkan runs
gave the NVIDIA driver an empty pipeline cache each time. Direct3D 12 runs
are always driver-warm because its cache has no per-process override.
[Testing](testing.md#frame-pacing) lists the commands.

### Results

The pools were created with the predicted counts in every run. This matrix
ran before patch 0064, so some specialized-shader compilers exited early
(see below). Medians:

| Backend, CPU, budget | First present (s) | Max shaders queued | Audio rebuffers per run | Process CPU (s) |
| --- | --- | --- | --- | --- |
| D3D12, 2 cores, auto (1/1/1) | 1.43 | 20 | 0, 6, 0 | 54.7 |
| D3D12, 2 cores, 0,4,0 | 1.35 | 22 | 0, 0 | 65.1 |
| D3D12, 4 cores, auto (2/2/1) | 1.74 | 22 | 0, 1 | 75.4 |
| D3D12, 4 cores, 1,1,1 | 1.42 | 27 | 0, 0, 0 | 70.2 |
| D3D12, 24 logical, auto | 1.52 | 0 | 0, 1, 0 | 83.3 |
| Vulkan, 2 cores, auto (1/1/1) | 2.11 | 7 | 3, 0, 0 | 66.8 |
| Vulkan, 2 cores, 0,4,0 | 1.98 | 2 | 4, 0, 0 | 67.7 |
| Vulkan, 4 cores, auto (2/2/1) | 1.79 | 0 | 1, 0, 0 | 74.3 |
| Vulkan, 4 cores, 1,1,1 | 2.60 | 19 | 10, 0, 0 | 71.1 |
| Vulkan, 24 logical, auto | 1.61 | 0 | 0, 0, 1 | 77.1 |
| Vulkan cold, 2 cores, auto | 7.22 | 19 | 55, 1, 3 | 53.8 |
| Vulkan cold, 2 cores, 0,4,0 | 5.91 | 20 | 10, 5, 3 | 54.5 |
| Vulkan cold, 4 cores, auto | 6.11 | 19 | 1, 2, 1 | 69.2 |
| Vulkan cold, 4 cores, 0,4,0 | 4.40 | 18 | 0, 0, 1 | 71.3 |

Two-core 1,1,1 cells equal automatic and are omitted. All specialized shaders
for the race were ready before the live race in most runs. The longest
two-core Direct3D 12 tail finished 9 seconds into the race while
ubershaders drew, without a rebuffer during racing. Time to the live race
was bimodal in every cell, including the full machine: about 15.5 s with 35
shaders, or about 30 s with 42 shaders. Every cold run took the slower route.
That split follows the game's warp sequence, not the worker budget.

Warm display-interval p95 was 8.4 to 9.3 ms in most cleanly presented cells,
the 120 Hz refresh. Run-to-run p99 swung between 8.5 and 35 ms within the same
cell, so it does not rank the budgets. Frame times from runs that Windows
composed instead of flipping independently were excluded: each dropped
thousands of presents, and every full-machine run fell into that state.
Unrelated test suites were also running on the machine. A Direct3D 12 run
in two cells ended silently after 40 s (exit codes -1 and 1) with no crash
report, and was not reproduced.

After patches 0064 and the thread-exit shim, the warm automatic and 1,1,1
cells were rerun on both backends with two and four cores (24 runs). In the
first two rounds every run built all 35 or 42 shaders, the last within
10 s of the live race. The third round coincided with outside load (process
CPU fell by about a third): the idle-priority compilers yielded, and one
two-core Direct3D 12 run had built only 12 of its 35 shaders when the
capture ended, while ubershaders drew and audio did not rebuffer. One four-core run
in that round rebuffered 85 times. Pool sizes still did not separate the
cells.

### Conclusion

The data does not justify a different default. Small CPUs already get one
worker per pool, warm shader work clears within about 10 s of the race on
an otherwise idle machine, and no budget changed race audio. Under outside
load the idle-priority compilers fall behind instead of the game. The only consistent signal is
cold Vulkan startup: four ubershader threads reached the first present
1.3 to 1.7 s sooner than the automatic one or two, on a once-per-driver-cache
cost that issue #83's pipeline reuse would remove. Three repeats with this
much variance are not enough to change RT64's formula, so the override
remains a measurement tool.

The measurement found two thread-lifecycle defects instead.

On Windows, a `std::thread` built with MinGW-w64 winpthreads frees GCC's
emulated thread storage before its `thread_local` destructors run ([GCC bug
80816](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=80816)), so every thread
that exits destroys its `thread_local` objects in freed memory. RT64's
ubershader threads exit during renderer setup while Plume's Vulkan pipeline
creation keeps nine `thread_local` vectors on them: 10 of 36 short windowed
Vulkan starts at the automatic counts aborted with heap corruption
(0xC0000374), 3 of 12 on two cores, 1 of 12 on four and 6 of 12 on all 24
logical CPUs, and 8 of 8 on two cores with four ubershader threads. The
window-close shutdown joins RT64, Plume, runtime and port threads that hold
more of them; on `main` 1 of 20 closes corrupted the heap. The MinGW link now
routes `__cxa_thread_atexit` through src/aero_thread_exit.c, which runs each
thread's destructors from a winpthreads key released before the storage key.
Afterwards 0 of 20 full-machine and 0 of 12 two-core Vulkan starts aborted.
Direct3D 12 starts were unaffected, and Linux uses native thread storage.

RT64's specialized-shader compilers set their run flag inside the thread
while the constructor cleared it after starting the thread. A compiler that
started first compiled one shader and exited; at shutdown 8 of 12 compilers
were already gone, and a one-compiler run (`D3D12-a55-w1_1_1-r1`) ended with
one shader built and 34 queued, drawing with ubershaders throughout. With
one compiler, as on two logical CPUs, that race decides whether specialized
shaders are ever built. The compilers, texture stream threads and texture
upload thread also cleared their flags without the mutex they wait on, so a
stop could land between a thread's check and its wait; the shutdown then
waited forever in `Application::end()`. Patch 0064 publishes the flags before
the threads start and clears them under those mutexes. With both fixes, 0 of
60 window closes crashed or hung, against 5 of 48 before (shim alone: 12 hangs
in 60).

### Limits and follow-ups

Affinity masks stand in for small CPUs; they keep the 3900X's cache, clock
and GPU. GPU time and Linux were not measured, and Direct3D 12 was never
driver-cold. Linux worker priority needs its own measurement before relying
on RT64's idle-priority compilers there.

## Shared performance and Android backports (November 2026)

Compared with Automobili Lamborghini: Recompiled through `0b13e40`, the ports
pin the same RT64 (`f0728a2`), Plume (`51b1ad4`), N64ModernRuntime (`cdf5abb`)
and RecompFrontend (`b1a1477`) revisions. The applicable changes are now build
inputs in [the patch manifest](../patches/series.json); the source-project
commit numbers below identify the reviewed implementation, not AeroGauge
measurements.

| Source change | AeroGauge implementation and boundary |
| --- | --- |
| `64481d4`, `b3aed7f`: frame matching | Patches 0060 and 0061 reuse sorted vectors and join call keys instead of repeatedly expanding equal-hash call pairs. Original matching order and the resulting pair sets are checked against the original container algorithm, including duplicate hashes and steady-state allocations. Applies to desktop and Android. |
| `725bf97`: stalled queue producers | Patch 0046 waits on condition variables instead of spinning while a GPU consumer holds the barrier; shutdown wakes both producer waits. Applies to desktop and Android. |
| `64481d4`: Android automatic resolution | Patches 0042 and 0059 bound Auto by an 80 million pixel/second budget and retain the narrow Adreno 615 system-driver 2x workaround. Manual and Original settings and desktop Auto retain their behavior. Tests cover aspect ratios and refresh rates; the budget is a starting policy inherited from the other port, not a measured AeroGauge optimum. |
| `96676ff`: frontend and audio lock scopes | SDL event collection precedes the frontend lock; batch dispatch, profile updates, sampling and rumble remain inside it. Patch 0032 adds the batch dispatcher while preserving the existing no-argument API. Audio opens/closes outside the device-state mutex and resamples under its own mutex; generation checks discard output prepared before a frequency, device or suspension change. |
| Android Vulkan fixes through `f3b751d` | Surface capabilities, native-window generations, retryable acquisition, resource retirement, descriptor-pool retry, bounded clears and mapped-memory cache maintenance are portable renderer fixes; see [Android](android.md) and [the patch inventory](../patches/README.md). |
| `51187bf`: controller-aware touch visibility | Retains AeroGauge's Auto/Always/Hidden policy and analog overlay. Device-change callbacks use SDL's joystick acceptance rule, replacing repeated device enumeration during drawing. Surface destruction releases held touch input. |

The settings refresh optimization in `8d208f2` is unnecessary here: AeroGauge
refreshes its settings on opening or explicit actions, rather than walking the
schema every visible frame. It already debounces settings persistence.
Lamborghini's rain, fog, replay, harness and vehicle changes depend on systems
or guest functions absent here. Its asynchronous save-state writer is not
ported: AeroGauge's developer save-state path has its own guest-memory and
renderer-safety limitations. Its Pak batching cannot be copied without
changing AeroGauge's guarantee that a successful guest write is already on
disk; retain that failure/acknowledgement contract until a separately tested
storage design replaces it. Background crash-symbol loading and renderer cost
telemetry remain separate opportunities; neither is required by these patches.

The fixed-descriptor-table and shader non-uniform fallback patches are also
excluded. The latter relies on Lamborghini's verified texture-LOD behavior;
removing SPIR-V capabilities without equivalent AeroGauge evidence would be
unsafe. The Vulkan readback backport extends a diagnostic interface absent
here and is not needed by normal presentation.

Verification commands and device acceptance limits are in
[Testing](testing.md#shared-renderer-and-platform-regressions). These changes
have host regression coverage; no AeroGauge before/after FPS, power or Android
frame-time improvement is claimed. Measure a fixed live race on the same
device before tuning the budget or changing defaults further.

Validation of this backport on Windows x64, GCC 15.2 Release: the game and
focused audio/frontend targets built; all 63 renderer/platform fixture tests,
the audio buffering/gain/locking tests, and both regional settings-schema tests
passed. The nine dependency-free host checks passed. A four-second USA headless
run reached VI retraces, generated non-silent PCM and joined all guest threads
on coordinated exit. The unchanged USA translation was reused for this host
build; no generated source was edited. Android ARM64 built with NDK
28.2.13676358, packaged as a debug APK, and passed `lintDebug`. No physical
Android run, desktop GPU
visual check or before/after frame-time measurement was performed.

## Culling, shader cache and overlay (January 2027)

These figures come from one Linux machine with four logical CPUs and the Vulkan
software driver lavapipe, at 1600x900 with the USA ROM. Use them for command
counts and relative start-up cost only. They say nothing about frame rates on a
real GPU, and Direct3D 12 was not measured.

### Whole-circuit culling

`AERO_FT_CULL=compare` switches culling on and off every eight frames. Each race
was paused and captured once a second. No pixel differed between the captures
on any course.

| Course, paused early in the race | Course commands | Drawn | Saved |
| --- | ---: | ---: | ---: |
| Canyon Rush | 10,128 | 4,147 | 59% |
| Bikini Island | 8,472 | 4,286 | 49% |
| Chinatown | 14,142 | 10,871 | 23% |
| Chinatown Jam | 16,898 | 12,960 | 23% |

The paused Chinatown views look down the length of the city, so most of it is
in the picture. Over five samples of a moving race the two Chinatown courses
saved 46% and 50%. Neo Arena and Neo Speed Way were not measured. Culling has no
distance limit, so nothing in the picture is dropped.

### Shader cache

The same start was run with an empty cache and again with the cache it left. The
driver's own disk cache was disabled for both.

| | Empty cache | 33 cached shaders |
| --- | ---: | ---: |
| Shaders ready at the first renderer report | 1 | 33 |
| First renderer report after launch | 9 s | 3 s |
| Highest 99th percentile frame time reported | 6,770 ms | 1,799 ms |

Each column is one run. lavapipe returned no useful pipeline data, so the gain
comes from the stored shader descriptions. Plume's Direct3D 12 backend keeps no
pipeline data, so only the shader descriptions can help there. That is untested.

### Overlay cost

`tests/measure_performance.ps1` has `overlay-off` and `overlay-detailed`
scenarios and fails when the detailed overlay costs 2% or more. It needs Windows
and has not been run for this change.

## Multisampled target memory (issue #228)

At 3840x2160 with MSAA4X and 16-bit color, one multisampled color target takes
about 253 MB. RT64 kept one for each of the game's four display buffers and one
for the boot logo. Windows placed most of them in system memory, although about
2 GB was free, and the GPU drew across PCIe. The DXGI budget did not report it.

Two patches address this:

- 0097 shares one multisampled texture between framebuffers of the same size and
  releases one that is no longer drawn to, which lowers the total.
- 0098 builds large Direct3D 12 targets from 16 MiB heaps, which Windows can
  place in the video memory that is free.

A standalone program that only clears 253 MB targets shows the placement effect.
It ran twice for each row, on a desktop using 7.6 GB of the card's 10 GB:

| Targets | One allocation each | 16 MiB heaps |
| --- | ---: | ---: |
| 1 | 0.7 and 22.6 ms | 0.8 and 0.8 ms |
| 3 | 42 and 58 ms | 1.0 and 1.0 ms |

The title demo was measured on 2 January 2027 with an RTX 3080 10 GB, driver
32.0.16.3020, Direct3D 12, a 120 Hz display and the Modern preset's picture
settings. Values are median presented frames per second. The last column has
another program drawing to a further 1.5 GB of video memory.

| | Effects | Ordinary desktop | Video memory nearly full |
| --- | --- | ---: | ---: |
| Neither patch | Original | 9 | not measured |
| 0097 only | High, reflective craft | 30 in the race | not measured |
| 0098 only | High, reflective craft | 120 | 12 and 24 |
| Both | High, reflective craft | 120 | 120 |

With 0097 alone the result depended on where Windows placed the shared texture:
another run stayed at 6-8 frames per second. Both patches together also bring the
boot logo to full speed from the first second. Other GPUs were not measured, and
0098 does not affect Vulkan.
