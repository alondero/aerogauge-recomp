# Dependency patch inventory

These files are build inputs. They are applied to pinned public submodules by
the supported build scripts. They are not a private fork and this page is not
an upstream proposal log.

Mod support uses the package manager already present in the pinned
N64ModernRuntime and RecompFrontend submodules. `src/aero_mods.cpp` registers
the AeroGauge ID and RT64 texture content, while CMake generates guards for
port-modified functions. Local frontend patch [0026](0026-recompfrontend-mod-failure-recovery.patch)
restores the manager controls if loading fails and the runtime returns to the
stopped state. Patch [0027](0027-recompfrontend-stale-focus-recovery.patch)
recovers navigation when a focused element disappears from the rebuilt visible
navigation tree.
Patch [0028](0028-recompfrontend-navigation-target-lifetime.patch) invalidates
navigation caches when children are destroyed or removed, including ancestor
lists that flatten descendants. Focused containers rebuild their live children,
and focusable empty containers remain navigation destinations. Wrapping retains
the current focus only when there is no other candidate. These prevent invalid
destination traversal without blocking movement into live settings controls.

The exact diff is in each patch file. This table gives the local purpose
and ownership question. [series.json](series.json) is the authoritative order
and platform selection for the desktop, Android, and PS5 build paths. Run
`python -B scripts/dependency_patches.py --check` after changing the manifest.
The shared applicator preflights every dependency and preserves staged and
unstaged local edits; conflicts stop setup instead of resetting submodules.
Use a separate clean worktree when target platforms have conflicting patch
contexts.

| Patch | Dependency | Local purpose and boundary |
| --- | --- | --- |
| [0001](0001-ultramodern-runtime-scheduler-audio-vi.patch) | N64ModernRuntime | Scheduler, VI timing, audio, and local diagnostic thread tracing. Separate generic runtime behavior from game policy before changing it. |
| [0004](0004-plume-d3d12-mingw-com-abi-struct-return.patch) | RT64 Plume | MinGW and Direct3D 12 COM ABI compatibility. |
| [0005](0005-rt64-mingw-gcc-compat.patch) | RT64 | MinGW compiler compatibility. |
| [0006](0006-rt64-interp-angular-velocity-matching.patch) | RT64 | Angular-velocity-aware interpolation matching. |
| [0007](0007-ultramodern-savestate-thread-context-relink.patch) | N64ModernRuntime | Thread-context relinking for the developer save-state tool. It is not a general save-state guarantee. |
| [0008](0008-rt64-skybox-stretch-parallaxless-backdrop.patch) | RT64 | AeroGauge sky and backdrop behavior. Keep camera policy out of a general renderer API. |
| [0009](0009-rt64-widescreen-split-subviewport.patch) | RT64 | Widescreen split-screen viewport behavior used by the port. |
| [0010](0010-rt64-viewproj-decompose-axis-aligned-pivot.patch) | RT64 | View and projection decomposition behavior used by HUD work. |
| [0011](0011-rt64-aspect-adjust-overscan-inset-viewport.patch) | RT64 | Aspect and overscan viewport handling. |
| [0012](0012-librecomp-pi-dma-completion-osiomesg.patch) | N64ModernRuntime | PI DMA completion message behavior. |
| [0013](0013-ultramodern-sp-task-synchronous-failsoft.patch) | N64ModernRuntime | Execute non-graphics RSP tasks before the game reuses their descriptor and signal completion even after a failed task. Required on Linux too: asynchronous audio failure can terminate the game during the Time Trial Pak check. |
| [0014](0014-librecomp-flush-eeprom-on-exit.patch) | N64ModernRuntime | EEPROM flush before the current process-exit path. |
| [0015](0015-runtime-host-config-storage.patch) | N64ModernRuntime | Host-owned configuration storage used by the settings integration. |
| [0016](0016-recompfrontend-integration.patch) | RecompFrontend | SDL, assets, settings, and frontend integration. |
| [0017](0017-runtime-game-presentation.patch) | N64ModernRuntime | Port-owned game presentation after the runtime update. |
| [0018](0018-ultramodern-graphics-config-snapshot.patch) | N64ModernRuntime | Return the graphics configuration by value. A live `set_graphics_config()` from the menu thread otherwise raced the game, VI, and graphics threads that read the accessor's reference after its mutex was released. |
| [0024](0024-recompfrontend-input-synchronization.patch) | RecompFrontend | Synchronize input-binding state and provide a locked binding snapshot for the port's SDL menu-toggle cache. |
| [0025](0025-recompfrontend-controller-cleanup.patch) | RecompFrontend | Collect detached and shutdown controller states on the SDL main thread so missed removal events or window teardown cannot leave frontend handles registered. |
| [0026](0026-recompfrontend-mod-failure-recovery.patch) | RecompFrontend | Local recovery fix restores Install, Refresh, and mod-toggle controls after a failed load. This general frontend behavior is a candidate for upstream RecompFrontend. |
| [0027](0027-recompfrontend-stale-focus-recovery.patch) | RecompFrontend | Recover directional navigation when the focused element is no longer present in its parent's rebuilt visible navigation list. |
| [0028](0028-recompfrontend-navigation-target-lifetime.patch) | RecompFrontend | Invalidate navigation caches on child removal, rebuild focused containers, retain focusable empty containers, and preserve the nearest-candidate search with a single-item wrap fallback. General frontend correctness fix; candidate for upstream RecompFrontend. |
| [0029](0029-recompfrontend-multiplayer-profiles.patch) | RecompFrontend | Legacy fallback before assignment, isolated and persisted player profiles, bounded assignment, and clearing detached references. Candidate for upstream RecompFrontend. |
| [0030](0030-recompfrontend-controller-reconnect.patch) | RecompFrontend | Process-local slot restoration using SDL serial plus model identity, duplicate-identity rejection, and disconnected-player guidance. Candidate for upstream RecompFrontend. |
| [0032](0032-recompfrontend-idempotent-controller-add.patch) | RecompFrontend | Check the opened controller's joystick instance ID on `SDL_CONTROLLERDEVICEADDED` and close the extra reference if already registered, preventing duplicate opens during startup replay or hotplug. Candidate for upstream RecompFrontend. |
| [0031](0031-ultramodern-coordinated-game-thread-shutdown.patch) | N64ModernRuntime | Stop/request/join contract for the guest threads so the owner can release RDRAM and the device resources in a defined order. The runtime owns the contract; the port owns the deadline and the fallback. |
| [0062](0062-runtime-main-graphics-event-waits.patch) | N64ModernRuntime | Replace idle 1 ms main and graphics polling with explicit lifecycle/shutdown wakes, a bounded main input deadline, and blocking graphics action waits. General runtime behavior; candidate for upstream N64ModernRuntime. |
| [0023](0023-rt64-adreno-endian-swap.patch) | RT64 | Spell the 16-bit byte swap with XOR instead of OR. The Adreno system Vulkan driver returns `VK_ERROR_UNKNOWN` from `vkCreateComputePipelines` for any compute shader containing the OR form, which previously left a null pipeline handle that crashed `vkCmdBindPipeline`. The masked fields are disjoint, so the result is identical on every driver. |

Patch [0062](0062-runtime-main-graphics-event-waits.patch) is a general
runtime scheduler change rather than AeroGauge game policy. The pinned runtime
polls the main loop every 1 ms and the graphics action queue with a 1 ms
timeout; upstream `main` at `e4342ae` retains those waits. The patch gives the
main thread a coalesced wakeup plus a configurable bounded input deadline,
makes the graphics queue fully blocking until work or a shutdown stop action.
Input processing remains port-owned through the configured 4 ms deadline.

Patch [0029](0029-recompfrontend-multiplayer-profiles.patch) enables the port's
two-player integration: gameplay keeps the legacy P1 mapping before assignment,
assigned devices poll only their own profiles, menu actions and hints follow the
controller sending them, controller profiles are distinct
per slot even for identical pads, and selections survive controls.json reloads.
Assignments stop at the configured player limit; detached controller references
are cleared without compacting slots. Compared with the pinned RecompFrontend
b1a1477, this adds behavior missing from its existing assignment/profile APIs.
These are reusable frontend changes; the two-player limit, responsive virtual
ports, SDL/presentation synchronization, and assist policy stay in AeroGauge.

Patch [0030](0030-recompfrontend-controller-reconnect.patch) caches physical
identity on SDL registration and reserves committed player slots. It restores
only a unique serial/model match, preserves selected profiles, and leaves
missing or ambiguous identities for manual assignment. Reservations are never
persisted. Compared with pinned RecompFrontend b1a1477, this adds reconnect
behavior to the existing assignment API. Upstream HEAD 2ddbfc8 (checked for this
change) still has no physical-slot restoration on controller removal or addition.
The port runs cleanup and restoration under its existing presentation lock,
before input sampling and rumble routing; SDL lifecycle ownership stays there.

Patch [0031](0031-ultramodern-coordinated-game-thread-shutdown.patch) adds the
coordinated shutdown contract to the runtime. The runtime owns the guest
threads, so it owns the part that only the runtime can decide: a guest thread
that is parked in the scheduler or in the external message queue has to be
released, and a guest thread that is running translated code has to reach a
point where it can unwind. `ultramodern::shutdown` publishes that contract:
`request()` stops new guest work and releases every registered guest thread,
`join_threads()` reports how many guest threads are still running, and the
owner decides what a non-zero result means. The port owns the deadline, the
store flushes, and the fallback; the runtime never decides how long a shutdown
may take. The guest threads are released by the same mechanism the runtime
already uses to destroy a thread (`thread_terminated`), so no new unwinding
primitive is introduced.

The same patch corrects two upstream defects that the shutdown exposes. A guest
thread that unwinds has to leave the guest message queue it was blocked on;
`thread_queue_remove` only ever compared the head of the queue, so it failed
to remove a thread that was not first in the queue, and the blocked threads are
ordered by priority rather than by arrival. The runtime also never signalled a
thread whose context had already been released, which turned a stale queue
entry into a use-after-free. Both are general runtime defects rather than
shutdown-specific behaviour, so they are candidates for the dependency's
upstream project.

## Application order

Android additionally applies [0019](0019-rt64-android-cross-build.patch) to
RT64, [0020](0020-plume-android-sdl-window.patch) to Plume,
[0021](0021-sdl-android-usb-receiver.patch) to the pinned Android SDL source,
and [0022](0022-recompfrontend-android.patch) to RecompFrontend. These adapt
host shader generation, SDL Vulkan surfaces and loader dispatch, RGBA presentation,
Android USB receiver registration, and frontend file-dialog/platform boundaries.
They follow the same pinned sources as desktop and are based on the
[Lamborghini Android implementation](https://github.com/alondero/automobililamborghini-recomp/tree/main/patches).
RT64 and frontend presentation formats must change together. These are temporary
platform compatibility patches; compare them with the pinned upstream before removal.

PS5 additionally applies patches 0084 to 0092. They are adapted from the
[Automobili Lamborghini PS5 port](https://github.com/alondero/automobililamborghini-recomp)
against the same dependency families, rebased to this repository's patch
series. They provide the SDL window-handle ABI, Prospero thread naming, the
linked-driver Vulkan entry point, SDL video/audio/controller drivers,
direct-memory guest memory allocation, external RT64 build targets, and the
unavailable-code-mod boundary. `scripts/build_ps5.py` applies them through the
same applicator; `build-ps5/deps/SDL` is a downloaded pinned source rather
than a submodule.

| Patch | Dependency | Local purpose and boundary |
| --- | --- | --- |
| [0084](0084-runtime-ps5-window-and-threads.patch) | N64ModernRuntime | Treat the SDL window pointer as the renderer handle on Prospero and use its thread-naming API. Platform compatibility; not AeroGauge game policy. |
| [0085](0085-rt64-ps5-platform.patch) | RT64 | Use the SDL window handle and Prospero thread naming in the renderer platform layer. |
| [0086](0086-recompfrontend-ps5-window.patch) | RecompFrontend | Pass the SDL window handle through the frontend boundary used by RT64 on PS5. |
| [0087](0087-plume-ps5-linked-driver.patch) | Plume | Initialize volk from the statically linked Mesa RADV `vkGetInstanceProcAddr` instead of searching for a system Vulkan loader. The PS5 package provides no separate loader. |
| [0088](0088-sdl-ps5-video.patch) | PS5 SDL | Add the fullscreen `VK_KHR_display` video driver and its Vulkan-surface implementation for the single game window. |
| [0089](0089-sdl-ps5-audio-and-controller.patch) | PS5 SDL | Add user-service, controller, audio-output, hotplug, rumble, and light-bar integration. Motion sensors use SDL's dummy driver. |
| [0090](0090-runtime-ps5-guest-memory.patch) | N64ModernRuntime | Allocate guest memory through the payload SDK's direct-memory shared-memory APIs and reserve its virtual range. Ordinary anonymous mappings exceed the title's memory budget. |
| [0091](0091-rt64-external-build-targets.patch) | RT64 | Let the outer PS5 build supply the host `file_to_c` and `nfd` targets without target-name collisions inside RT64. |
| [0092](0092-recompfrontend-ps5-mods.patch) | RecompFrontend | Replace the package install path with an explanation that PS5 code mods are unavailable, and recognize `.prx` only where executable-module support exists. Texture-pack installation is not exposed through this path on PS5. |
| [0093](0093-runtime-ps5-game-thread-stacks.patch) | N64ModernRuntime | Create game threads with an explicit 4 MiB pthread stack on Prospero, and install a per-thread alternate signal stack in each. The platform's default thread stack is far smaller than desktop defaults, which is a genuine overflow hazard for deep host call chains, and POSIX alternate signal stacks are not inherited by new threads. This is unrelated to the race-entry crash in issue 224, which was a compiler bug. |

The shared applicator reads [series.json](series.json); build scripts contain
no separate patch lists. Inventory validation rejects unlisted patch files,
missing files, duplicate entries, and unknown platforms. The documentation
checker validates hunk counts; application to the pinned sources verifies
that the composed series still applies.

## Maintaining a patch

1. Start from the pinned dependency commit.
2. Apply the existing patches in the manifest order for the target platform.
3. Make the smallest dependency change and add a focused test when possible.
4. Export the change as a numbered patch. Do not edit a patch by hand without
   validating its hunk counts and application.
5. Decide whether the change is AeroGauge-specific, a temporary compatibility
   fix, or a candidate for the dependency's upstream project.
6. Update series.json, this inventory, and the relevant test or reference page
   in the same pull request.

If a patch no longer applies, stop and review the dependency change. Do not
reset unrelated submodule work or silently refresh the patch.

## Renderer boundary

RT64 owns general display-list interpretation, presentation, aspect handling,
interpolation, extended GBI commands, and texture replacement. The port owns
ROM-specific HUD classification, course geometry policy, game presentation,
and the SDL/runtime wiring.

A general renderer fix needs a small reproducer and an upstream proposal. A
game-specific display-list rule belongs in the port. A compiler or platform
compatibility patch should stay small and should be removed when the pinned
upstream supports the same toolchain.

## Shared performance and Android fixes

The following backports use the same pinned dependency revisions as the
[Automobili Lamborghini implementation](https://github.com/alondero/automobililamborghini-recomp/tree/0b13e40/patches).
Numbers are retained from that series for traceability; gaps are intentional.
Patch 0032 is AeroGauge's adaptation of the host event-batching seam. Patch
0068 comes from a later change in that series, at the same pinned
RecompFrontend `b1a1477` and RmlUi 6.0, rebased onto this frontend series with
its event dispatch moved into a testable header and its on-screen keyboard
calls replaced by AeroGauge's patch 0071. These
are generic dependency/platform fixes, candidates for upstream comparison and
submission. They do not contain Lamborghini guest-address policy. The pinned
sources lack these behaviors; no dependency pin is advanced by this series.

| Patches | Dependency | Contract |
| --- | --- | --- |
| [0032](0032-recompfrontend-batched-input-events.patch) | RecompFrontend | Dispatch an SDL event batch under the frontend lock after the host collects it without that lock. Preserve binding completion and game-start notification. |
| [0041](0041-plume-variable-descriptor-pool-retry.patch) | Plume | Retry variable descriptor allocations using layout capacity when the driver exhausts an undersized pool. |
| [0042](0042-rt64-adreno-615-automatic-resolution-limit.patch), [0059](0059-rt64-android-automatic-resolution-budget.patch) | RT64 | Android Auto-only scale limits; desktop and manually selected scales are preserved. Patch 0059's include context is adapted to AeroGauge's renderer without the other port's render hooks. |
| [0043](0043-plume-vulkan-clear-rect-bounds.patch) | Plume | Clip Vulkan clear rectangles to the active render area. |
| [0046](0046-rt64-queue-barrier-wait.patch) | RT64 | Sleep on queue barriers and wake producers on consumer advancement or shutdown. |
| [0047](0047-plume-vulkan-surface-capabilities.patch), [0049](0049-plume-android-surface-format-without-gralloc-probe.patch) | Plume | Honor supported surface extent, image count, alpha, transform and usage; avoid the Android gralloc format probe. |
| [0048](0048-sdl-android-vulkan-surface-lifecycle.patch), [0054](0054-sdl-android-native-window-generation.patch) | Android SDL | Keep EGL operations off Vulkan windows; publish retained native-window snapshots and replacement generations. |
| [0050](0050-plume-vulkan-mapped-memory.patch), [0051](0051-plume-vulkan-mapped-memory-contract.patch), [0052](0052-plume-vulkan-map-failure-recovery.patch), [0053](0053-plume-vulkan-nested-read-map-guard.patch) | Plume | Maintain noncoherent mapped-memory caches, enforce byte ranges and balanced map references, recover failed maps and reject unsafe nested reads. |
| [0055](0055-plume-android-surface-recovery.patch), [0056](0056-rt64-present-resource-retirement.patch) | Plume and RT64 | Recover replaced Android surfaces; submit only acquired images and retire attachments/semaphores after GPU completion. Preserve resources when completion cannot be established. |
| [0057](0057-runtime-app-suspension.patch) | N64ModernRuntime | Freeze the shared guest clock, VI and timer deadlines while suspended, without resume catch-up. The port combines Activity/dialog and SDL surface pause reasons. |
| [0060](0060-rt64-frame-matching-reused-containers.patch), [0061](0061-rt64-frame-matching-joined-call-keys.patch) | RT64 | Reuse matching storage and join distinct call keys while preserving candidate pair sets and order. |
| [0062](0062-rt64-coordinated-queue-shutdown.patch) | RT64 | Signal the present and workload queues before joining either thread, then destroy the queues only after both joins. This breaks their cross-queue shutdown waits without destroying either object while the other thread can still use it. Candidate for upstream RT64. |
| [0063](0063-rt64-worker-budget.patch) | RT64 | Let the host set the specialized-shader, ubershader and texture-stream worker counts through `ApplicationConfiguration`; zero keeps the pinned automatic formula for that pool. The port uses it only for the `AERO_RT64_WORKERS` measurement override. Upstream `main` (d9817c6, checked December 2026) still sizes the pools inline in `Application::setup`; candidate for upstream RT64. |
| [0064](0064-rt64-worker-thread-lifecycle.patch) | RT64 | Publish the specialized-shader compiler and texture upload run flags before starting those threads, and clear every compiler, texture stream and upload run flag under the mutex its thread waits on. A compiler used to set its own flag after the constructor cleared it, so one that started quickly compiled one shader and exited; with one compiler, as on two logical CPUs, the game could stay on ubershaders. An unlocked stop could also land between a worker's predicate check and its wait, and `Application::end()` then waited forever on window close. `tests/test_rt64_worker_thread_lifecycle.py` runs both handshakes. Upstream `main` (d9817c6, checked December 2026) has both races; candidate for upstream RT64. |
| [0073](0073-rt64-hlslpp-strict-aliasing.patch) | RT64 | Build RT64 and every target that links it with `-fno-strict-aliasing` on GCC and Clang. hlslpp's matrix `operator[]` returns a vector reference into the matrix's own storage, so GCC 15 at `-O2` drops the element writes and RT64's matrix helpers return zeros or garbage. The `viewproj_decompose` test takes its options from the `rt64` target, so it fails without this patch. hlslpp `master` (checked December 2026) still has the cast; candidate for upstream RT64 or hlslpp. |
| [0068](0068-recompfrontend-menu-touch.patch) | RecompFrontend | Touch gestures for the RmlUi menus. SDL already turns the first finger into mouse events, so a tap clicked, but a list could only scroll by its thin scrollbar and a cursor-style hover stayed where the finger lifted. A vertical drag of 20 density-independent pixels or more now scrolls the nearest vertically scrollable container and drops the hover chain so the release does not click the row it started on; a release at 0.3 density-independent pixels per millisecond or faster, within 60 ms of the last motion, flings with RmlUi's smooth scroll. Dragging past either end re-anchors there. Presses on draggable elements (slider handles, scrollbar bars) keep RmlUi's drag. Lifting the finger clears hover. Only mouse events with `SDL_TOUCH_MOUSEID` start, move or release a gesture; `SDL_FINGERUP` clears hover when no touch press is held, and every event ends a gesture while the menu does not capture the mouse. The gesture makes no SDL call. The gesture is `recompui/src/core/ui_touch_scroll.h`, byte-identical to the [Automobili Lamborghini patch 0068](https://github.com/alondero/automobililamborghini-recomp/pull/480). Unlike that patch, the event dispatch is `recompui/src/core/ui_touch_events.h`, which `ui_state.cpp` calls so the `frontend_touch_scroll` test can drive the production path with real `SDL_Event` values, and the on-screen keyboard is left to 0071. That port compared it on 2026-12-09 with [upstream `main` at `2ddbfc8`](https://github.com/N64Recomp/RecompFrontend/blob/2ddbfc8adcfe9ba26520441f14488861fdcefef7/recompui/src/base/ui_state.cpp), which, like pinned `b1a1477`, forwards touch-synthesized mouse events unchanged; the pinned RmlUi 6.0 scrolls only by wheel, middle-button autoscroll or scrollbar. Generic frontend behavior; candidate for upstream RecompFrontend. See [touch input](../docs/frontend.md#touch-input). |
| [0071](0071-recompfrontend-screen-keyboard-main-thread.patch) | RecompFrontend | AeroGauge's own patch, not from the other port. Shows the platform's on-screen keyboard for a focused RmlUi text field without calling SDL off the SDL main thread. RmlUi asks for the keyboard from the frontend event loop in RT64's draw hook on the present thread; `recompui/src/core/ui_screen_keyboard.h` records that request in a queue with its own lock, and the new public `recompui::apply_screen_keyboard_request(SDL_Window*)` applies the latest one with SDL's text input calls. The host calls it on the SDL main thread; AeroGauge does so from `aero::menu::update()`. It does nothing where SDL reports no screen keyboard, so desktop text input is unchanged. The other port's patch 0068 calls these SDL functions from the draw hook instead. Pinned `b1a1477` and upstream `main` at `2ddbfc8` use the plain `SystemInterface_SDL`, whose keyboard hooks are RmlUi's no-ops. `frontend_screen_keyboard` covers the request path through real RmlUi focus and the apply decision with recorded SDL calls. Candidate for upstream RecompFrontend. |
| [0072](0072-recompfrontend-settings-sections.patch) | RecompFrontend | AeroGauge's own patch, not from the other port. Adds `recompui::config::add_section(config_id, first_option_id, title)`, which draws a heading above an option on a config page and hides it when every option in its section is hidden. Also draws an enumeration's details label in the normal text colour, because the primary colour was hard to read on the page background, and fades a number option's slider while it is disabled, which previously looked the same as an enabled one. Pages without sections keep their layout. Pinned `b1a1477` has no option grouping. `frontend_settings` covers the pages that use it. Generic frontend behavior; candidate for upstream RecompFrontend. |
| [0074](0074-recompfrontend-builtin-mod-rows.patch) | RecompFrontend | Lets the host add built-in rows below the installed packages in the Mods list, with its own controls in the details panel. Rows stay outside package ordering and dragging. `src/ui/aero_texture_pack_ui.cpp` uses it for the HD texture pack downloads. Adapted from the Automobili Lamborghini port; generic frontend behavior, candidate for upstream RecompFrontend. |
| [0075](0075-recompfrontend-game-action-inputs.patch) | RecompFrontend | Adds two host-defined game actions to the controls page and `profiles::get_game_action(player, input)`, which reads one without folding it into an N64 button. AeroGauge names them Look behind and Quick restart. `profiles::set_trigger_bindings_ignored(bool)` stops analog trigger axes from also pressing the N64 buttons they are bound to while the port reads them as pedals. Generic frontend behavior, candidate for upstream RecompFrontend. |
| [0076](0076-rt64-mirrored-view-culling.patch) | RT64 | Adds `EnhancementConfiguration::F3DEX::mirroredViewCulling`, off by default. While it is on, a perspective view that flips handedness swaps the face it culls, so mirror mode can negate one projection scale although the game's display lists set their cull modes in ROM. Upstream `main` (checked December 2026) has no equivalent; candidate for upstream RT64. |
| [0077](0077-rt64-reversed-view-cut.patch) | RT64 | Treats two consecutive views that face away from each other as a camera cut instead of blending them. Interpolating a half turn collapses the view in the frames between, which showed when looking behind. Upstream `main` (checked December 2026) still blends them; candidate for upstream RT64. |
| [0078](0078-rt64-texture-filtering-choices.patch) | RT64 | Adds `UserConfiguration::pointFiltering`, off by default, and `UserConfiguration::maxAnisotropy`, 16 by default, which is read once when the samplers are created. With `threePointFiltering` off, rectangles the game draws without filtering keep their hard edges instead of showing seams. Upstream `main` (checked December 2026) has neither option and filters every rectangle; candidate for upstream RT64. |
| [0079](0079-rt64-scene-effects.patch) | RT64 | Adds the extended command `G_EX_SCENEEFFECTS_V1`, which applies bloom, radial blur, color grading and a vignette to everything drawn so far inside the current scissor, so what the game draws next, such as its race display, stays sharp. Each strength travels in the command. A display list without the command renders as before and allocates nothing; extended command numbers that have no handler are now ignored. The command is number 0x40, clear of the 0x34 that upstream `main` (checked December 2026) assigned to another command. Upstream has no such effects; candidate for upstream RT64. |
| [0080](0080-plume-vulkan-scissor-bounds.patch) | Plume | Starts a Vulkan scissor no further left or higher than the target. RT64 shifts edge-pinned rectangles by up to a few pixels to line up with whole N64 pixels, which gives a scissor at x = -2 at 1600x900. Vulkan forbids that, and the Linux software driver then drops the draw, which removed the clock, map and gauges from the widescreen race display. Direct3D 12 accepts it. The pinned Plume passes the offset through unchanged; candidate for upstream Plume. |
| [0081](0081-rt64-steady-frame-rate.patch) | RT64 | Takes the middle of the last three game frame lengths as the rate to interpolate from. RT64 needed all three to match, so one late frame switched interpolation off for about a tenth of a second and showed as a stutter at high frame rates. A lasting change is still followed within two frames. Upstream `main` was not compared for this patch. |
| [0082](0082-rt64-sync-wait-times.patch) | RT64 | Records in `State::syncWaits` how long the last full synchronization waited for the GPU, texture uploads and the render queue. The port logs them for slow display lists after a race. Behavior is unchanged. Upstream `main` was not compared for this patch. |
| [0083](0083-rt64-keep-textures.patch) | RT64 | Keeps up to 1,024 textures instead of dropping each one within 128 frames of its last use. Scenery was dropped and uploaded again every lap, which stalled frames for up to 28 ms. Above the limit, and for textures holding a streamed replacement, the old age rule applies. Upstream `main` was not compared for this patch. |
| [0094](0094-rt64-dynamic-resolution.patch) | RT64 | Adds `SharedQueueResources::setDynamicResolution(scale, limit)`, which multiplies the resolution of the next workload, and optional render hooks that report each rendered frame's total and GPU time and each presented image. Render targets are allocated for the limit, so a new scale changes only the area drawn inside them. At the default scale of 1, and without hooks, rendering is unchanged. Upstream `main` was not compared for this patch. |
| [0095](0095-rt64-shader-cache.patch) | RT64 | Keeps the descriptions of the specialized shaders a session used, and the driver's pipeline data, in one file named by the host. The next start compiles them in the background before the game asks. The file carries the graphics API, device, driver, shader library and host version, and is ignored when any of them differs or its checksum fails. Without a path nothing is read or written. Upstream `main` was not compared for this patch. |
| [0096](0096-plume-pipeline-cache.patch) | Plume | Adds `RenderDevice::loadPipelineCache` and `getPipelineCache`, which do nothing by default. Vulkan implements them with a `VkPipelineCache` used for graphics and compute pipelines. Upstream `main` was not compared for this patch. |
| [0097](0097-rt64-shared-multisampled-surfaces.patch) | RT64 | Color targets of the same size take turns with one multisampled texture instead of owning one each. A target's picture is resolved when another target takes the texture and restored when it returns, and a texture unused for 12 rendered frames is released. Samples are averaged at each handover, so drawing over an older picture starts from its resolved pixels. The native-resolution renderer and targets without MSAA are unchanged. Upstream `main` was not compared for this patch. |
| [0098](0098-plume-d3d12-tiled-targets.patch) | Plume | On Direct3D 12, builds single-level 2D color and depth targets of 32 MiB or more from 16 MiB heaps (reserved resources). Windows can leave one larger allocation in system memory while enough video memory is free in smaller pieces. Each target is mapped and discarded before it is returned. Devices below tiled resources tier 2, and any target that cannot be built this way, keep the ordinary allocation. Vulkan is unchanged. Upstream `main` was not compared for this patch. |

The shared RT64, Plume and runtime fixes in the preceding table are listed
for Windows, Linux and Android unless the manifest says otherwise. The PS5
series above is platform-specific. Android-only policies are compile-time
guarded. SDL patches apply only to their platform-specific pinned sources. Patch 0022 already selects the matching Android frontend RGBA
format, so the other port's patch 0045 is unnecessary here. The pair of surface
recovery patches 0055/0056 and SDL generation patch 0054 must remain together.
See [the performance comparison](../docs/performance.md#shared-performance-and-android-backports-november-2026)
for excluded game-specific changes and evidence limits.
