# Renderer reference

The normal player renderer is
[RT64](https://github.com/rt64/rt64), pinned by this repository at
[f0728a2](https://github.com/rt64/rt64/tree/f0728a2520d5aa735886240de3fee75cc805f6d6).
The parent gitlink is the version used by the build. Before removing or
refreshing a local patch, compare it with that exact source.

## What RT64 already owns

RT64's public project documentation covers:

- N64 display-list interpretation;
- D3D12, Vulkan, and Metal backends;
- output scaling and arbitrary aspect ratios;
- limited display-list interpolation;
- extended GBI commands;
- texture replacement and texture dumping; and
- host presentation and renderer resource management.

The public [extended GBI header](https://github.com/rt64/rt64/blob/main/include/rt64_extended_gbi.h)
defines commands such as rectangle alignment and scissor control. The
[texture-pack guide](https://github.com/rt64/rt64/blob/main/TEXTURE-PACKS.md)
describes the asset replacement boundary.

The port should not reimplement those services in game code. Its renderer
responsibility is to pass the correct window, task, ROM, settings, and
game-specific evidence to RT64.

RT64's Original presentation rate follows its detected guest frame cadence.
Manual and Display set presentation targets and can interpolate additional
output frames between guest graphics workloads. The host display cadence
depends on the swapchain, compositor and display. The guest's VI retraces
and changes to `VI_ORIGIN` are independent signals. The latter counts guest
framebuffer changes and is a proxy for rendered guest progress. Compare those
signals with elapsed time and the race clock when checking game speed.
The [acceptance record](../graphics-acceptance.md) tracks measured coverage.

## Headless renderer

stub_renderer.cpp is a software renderer used for bounded tests and captures.
It reads guest RDRAM and writes a private host framebuffer. It does not write
guest state and it is not the normal player renderer.

It covers the display-list, matrix, texture, lighting, fog, and combiner
subset needed by the port's current boot and capture tests. Unsupported
formats and some texture level-of-detail behavior use a limited fallback.
Passing a headless test does not prove that RT64 or a physical graphics device
will produce the same image.

The instrument models the game's F3DEX v1 `gsSPSetOtherMode` encoding: byte 1
is the shift and byte 0 is the bit length. The later F3DEX v2 formula stores
different values and must not be used to decode this game's render modes. Its
viewport maps normalized device z from `[-1, 1]` into depth `[0, 1022]`; the
near and far clip planes are therefore part of the comparison when a capture
lacks geometry. In particular, the fog window close to normalized z 1 means
far-plane clipping changes what fog can conceal.

## Local and upstream responsibilities

| Behavior | Current owner | Status |
| --- | --- | --- |
| Normal display-list interpretation and presentation | RT64 | Upstream-supported |
| Widescreen output and standard aspect settings | RT64 plus port configuration | Upstream-supported capability; port defaults are project policy |
| Rectangle alignment and wide scissor commands | RT64 extended GBI plus the HUD seam | Upstream command support; AeroGauge classification is project-specific |
| Texture packs and dumps | RT64, configured by the port | Upstream-supported path; the port's file settings are local |
| Retail course registration and node drawing | aero_course_registry.c and aero_render_nodes.c | Recovered game code |
| Frame arenas, scene render dispatch, and graphics task packaging | aero_frame_render.c | Recovered game code |
| Full-course geometry registration | aero_full_track.cpp | AeroGauge-specific transitional bridge |
| Per-view culling of full-course geometry | aero_full_track_culling.h, aero_display_list_bounds.cpp | AeroGauge-specific; drops course lists whose bounds are outside the picture |
| Craft lighting and reflections | aero_craft_light.cpp | Port enhancement, off by default |
| Exhaust ribbons, wingtip trails, sparks and spray | aero_fx_modern.cpp, aero_fx_overlay.cpp | Port enhancement, off by default |
| Dynamic resolution decisions | aero_drs.cpp | Port policy; RT64 patch 0094 applies the scale |
| Multisampled target memory | RT64 patch 0097 | Framebuffers of one size share a multisampled texture; each keeps its own resolved picture |
| Large Direct3D 12 target placement | Plume patch 0098 | Color and depth targets of 32 MiB or more are mapped to 16 MiB heaps |
| Shader cache file | RT64 patch 0095 and Plume patch 0096 | Generic; the port chooses the path |
| Racer-shadow depth comparison | aero_shadow_depth.cpp, called from rt64_renderer.cpp | AeroGauge-specific task display-list correction |
| Widescreen HUD retagging and needle matrix shift | aero_hud_widescreen.c | AeroGauge-specific display-list rewrite |
| Draw-distance replacement | aero_draw_distance.cpp | AeroGauge-specific native replacement |
| Full-screen overscan removal | aero_scene_scissor.c | AeroGauge-specific viewport-builder recovery |
| Headless software renderer | stub_renderer.cpp | Test and capture instrument, not the player renderer |
| Window and input wiring | main.cpp and aero_menu.cpp | Port integration |

The distinction matters. A local rule about AeroGauge's HUD coordinates does
not belong in RT64. A general interpolation or viewport defect should be
reduced to a small renderer test and proposed upstream.

## AeroGauge display-list behavior

### Frame arena ownership

[aero_frame_render.c](../../src/aero_frame_render.c) owns the game side of a
frame. The game thread runs it after message processing. Two frame records of
0x18BE0 bytes start at USA 0x8016C518 and Japan Rev A 0x80169518.

| Record offset | Contents | Cursor holder (USA / Japan Rev A) |
| --- | --- | --- |
| +0x00 | libultra scheduler task | |
| +0x58 | Four layer viewports; segment 2 points here | |
| +0x98 | 20 light records of 0x28 bytes | 0x8016C50C / 0x8016950C |
| +0x3B8 | Projection matrices | 0x8016C514 / 0x80169514 |
| +0x7B8 | Node matrices | 0x8016C510 / 0x80169510 |
| +0x6BB8 | Display list, through +0x18BB7 | 0x8016C508 / 0x80169508 |
| +0x18BB8 | Task-done message | |
| +0x18BD8 | Color buffer address | |

- **Lifetime:** a record is writable from cursor setup until `osSendMesg` gives
  its task to the scheduler. It is then read-only until the done message lowers
  the in-flight count (USA 0x8008B850). The builder skips a frame while two are
  in flight, which is the only guard against reusing a live arena.
- **Buffers:** the two records alternate. Color buffers rotate through three
  images at 0x80200000 with a 0x25800-byte stride. The depth buffer is
  0x801DA800.
- **Thread boundary:** the game thread writes the arena and the task. Everything
  after `osSendMesg` belongs to the recovered `__scSchedule`, the runtime, and
  RT64. Scheduler retrace and completion handlers are not part of this unit.
- **Byte order:** records are guest big-endian and use the N64Recomp memory
  helpers.
- **Failure behavior:** no cursor is checked against its arena end. An overflow
  runs into the next field, as it does in the original.

Scene 5 renders through the 2D dispatcher, which clears the buffers itself.
Scene 2 also skips the shared clear, and scene 1 draws nothing. Scenes 0, 3, 4,
and 6 through 9 clear the depth and color buffers first. The builder returns the command count,
which the packager multiplies by eight for the task's data size.

### Draw distance and fog

AeroGauge's visible pop-in comes from one global 500-world-unit far clip
plane. The original projection path uses near plane 5 and matrix scale 3, and
all 11 projection setups call `guPerspectiveF` at USA `0x8006BA60`: nine scene
setups pass the far plane as a float immediate and the two in-race camera
methods pass it through the camera structure at offset `+0x10`.

The original fog parameters (`fm=25600`, `fo=-25344`) occupy only normalized
device-coordinate z values in `[0.99, 1.0]`. Because that is a thin curtain at
the far plane, fog never masked the original pop-in. Scaling only the far
plane stretches the same fog window across the newly visible range. At the
default scale of 100, the finite far plane is 50,000 world units; geometry
that the original game could show remains unfogged, distant geometry retains
gradual haze, and anything still clipped at the far plane enters fully fogged.

`atmospheric_haze` replaces that window with one made for the current draw
distance. `aero_setup_course_lighting()` asks `aero_haze_course_fog()` for the
fog record; under Original it returns the ROM's values unchanged.
`src/aero_haze_math.c` holds the rest:

- **Tint:** one colour per course, sampled from the sky just above the horizon.
- **Strength:** Subtle reaches 50% and Cinematic 80% at infinity. When the far
  plane is 2,000 units or closer, both reach 100% there to hide pop-in.
- **Range:** `fog far - fog near` must be a power of two. The game divides the
  fog offset as an unsigned number, and for a near value above 500 the wrapped
  quotient is only right for a range that divides 2^32. Other ranges fog the
  whole scene or none of it. The start distance therefore moves a little to fit.
- **Off:** starts the fog at the far plane.
- **Live changes:** `aero_haze_tick()` rewrites the scene's fog record on the
  game thread each scene frame while haze is on, and once more when it returns
  to Original.

Fog is computed per vertex, so a long polygon that starts beside the car picks
up a little haze before the start distance.

Post-processing runs inside the frame rather than on the finished picture. In a
race view the game draws the course camera first and the race display after it.
`aero_scene_effects_finish_view()` appends one RT64 extended command between the
two, so the race display, pause menu and settings menu are never blurred or
recolored.

- **Command:** `G_EX_SCENEEFFECTS_V1` carries four strengths from 0 to 255:
  bloom, radial blur, vignette and grade. With all four at zero nothing is
  appended, so Off leaves the display list and the renderer's work unchanged.
- **Split screen:** each view gets its own command. The renderer limits the
  effects to the current scissor, and the blur is reduced to 60%.
- **Speed blur:** starts at 35% of full speed. Turbo supplies the last 40% of the
  strength. It is zero while paused and outside the countdown and the race.
- **Passes:** a threshold pass, a four-level blur pyramid that starts at most 360
  pixels high, and one composition pass. Radial blur, the ACES curve, vibrance
  and the vignette share the composition pass, in linear light.
- **Guest memory:** the seam reads the scene, the phase, and each player's speed
  and Turbo timer. It writes only to the display list, on the game thread.

`src/aero_post_process.c` turns the settings and the car's state into strengths.
The software test renderer does not support the command, so it is never sent one.

The replacement keeps libultra's `guPerspectiveF` math and ROM-derived
rounding behavior, including the ROM's degree-to-radian constant and the
`perspNorm` branch. `draw_distance_scale` means:

| Value | Meaning |
| --- | --- |
| 0 | Infinite far plane: `m22=-1`, `m32=-2*near` |
| 1 | Original 500-unit far plane |
| Greater than 1 | Finite scaled far plane |
| Negative or NaN | Rejected by clamping; the original plane is used |

The math core is host-tested independently of the recompiler. The recompiled
game reaches it through the native `guPerspectiveF` replacement rather than a
display-list rewrite.

### Overlapping Chinatown roads

Chinatown's zone-4 section `0x803C8220` has upward-facing wall tops at height
150, coplanar with the elevated road in zone 26. The original three-zone PVS
hides those tops from the later road, but the section has no hw4 bit `0x10`.
Always drawing it in full-course mode causes coloured strips to fight with the
floor. Chinatown Jam's corresponding wall-top mesh is zone 9's `0x803CD540`.
Japan Rev A relocates these meshes to `0x803C82B0` and `0x803CD5D0`; their
vertices and zone assignments match the USA meshes.

The existing section policy keeps these exact track/zone/display-list matches
on the original PVS path. They still render when the craft reaches the earlier
road, while ordinary neighbouring meshes keep full-course visibility. The
policy and registrar tests cover entry, exit, course-cache reuse, and both
regional layouts.

The USA reproduction uses the saved Chinatown section 133, whose zone 19 sees
zones 26/27/25. Windows D3D12 captures at 1280x720, 4x MSAA, and draw-distance
multiplier 100 show the floor strip before the fix and a clean floor after it.
The test replay forces a section transition so the game's cached section lists
are rebuilt; merely restoring a stationary snapshot can keep the old lists.

### Racer shadows and tunnel occlusion

In the USA race display list, the course writes depth with render modes
`C8112078` and `C8110038`. The root list then sets geometry mode `00002000`
and render mode `00504240` for eight racer-shadow display lists. Those shadow
settings disable both `G_ZBUFFER` and `Z_CMP`, so their dark quads can blend over
a tunnel wall even when the racers are behind it. The following car-mesh mode is
`00552078`; later HUD passes also use `00504240` and must not be changed.

The game-specific correction in [aero_shadow_depth.cpp](../../src/aero_shadow_depth.cpp),
called from [rt64_renderer.cpp](../../src/rt64_renderer.cpp), recognizes that
exact shadow setup after a depth-writing course mode and before each car-mesh
mode. On the graphics thread, before RT64 consumes the current task's root
list, it enables `G_ZBUFFER`, `Z_CMP`, and `ZMODE_DEC` for each matching shadow
pass while leaving depth writes off. RT64 maps ordinary `Z_CMP` to a strict `LESS` test;
the projected racer shadows lie on the course surface and can have equal depth,
so that test can flicker as depth values round. `ZMODE_DEC` uses RT64's per-pixel
coplanar-depth tolerance for the shadows while still rejecting tunnel-wall depth.
The scanner reads guest 32-bit display-list words through N64Recomp's memory
helper, starting at the 8-byte-aligned task root and never reading the prefix
before it. Every access stays within 8 MiB RDRAM; the scan stops at `G_ENDDL`
or a 200,000-command safety cap. The runtime submits one root display list per
graphics task; a root may still contain multiple viewport/course/shadow/car
sequences, so the scanner resets its course gate after each car mode and keeps
looking until the list end. A later HUD command reusing `00504240` has no fresh
course mode and remains untouched. The same scanner is host-testable with
synthetic RDRAM. It leaves unexpected patterns intact. `AERO_SHADOW_TRACE=1`
logs its counts when they change. In a race with visible racers, `patched=0`
means the correction did not apply. HUD passes that reuse `00504240` count as
`unpatched`, so a nonzero `unpatched` value alone is not a fault. A future named
game-source patch to the shadow-list builder should replace this RDRAM bridge.

The diagnostic capture is an unpaused replay of a saved Bikini Island tunnel
race: the original player renderer shows moving dark flecks on the lower-right
wall; the decal-corrected player renderer hides them and retains the visible
player shadow on the tunnel floor. A second replay accelerates from an
eight-racer Canyon Rush start. With strict depth comparison, the player's
shadow disappears and returns on the flat starting straight; with decal
comparison it stays visible over the road and starting-grid markings. This
comparison uses Windows D3D12, 8x MSAA, and the original game frame rate, so
the dropout does not depend on interpolated frames. The corrected road shadow
also remains visible with refresh rate set to Display. These captures cover the
reported surface-depth failure and tunnel occlusion, not every course or GPU
backend.

### VI colour correction

The USA ROM disables VI gamma correction and gamma dithering. Its startup
function at `0x8001E4E0` calls `osViSetSpecialFeatures(0x5A)` at `0x8001E528`.
The callee at `0x8006CAA0` also enables divot and dither filtering, producing
control word `0x13012` from the mode's `0x311E`. These are OS feature flags;
their bit positions differ from the VI control-register bits.

The symbol generator must identify this callee as `osViSetSpecialFeatures`
so N64Recomp routes it through librecomp to ultramodern's live VI state.
Leaving it as a translated function only updates the unused guest
`__osViNext` context. RT64 then receives `0x311E` and applies unwanted gamma
brightening during presentation. No renderer brightness adjustment is needed:
the game already specifies the correct behaviour through the public VI API.

The ROM's guest VI context in ares v147 reads `0x13012` as well. Its MMIO
readback reports `0x3012` because that version's
[VI register reader](https://github.com/ares-emulator/ares/blob/v147/ares/n64/vi/io.cpp)
returns only the low 16 control bits. Compare gamma bits or the guest context
when using that emulator as a reference. The `vi_special_features` test
checks RT64's live register input during startup and after entering a race.

### HUD display lists

The widescreen HUD pass checks the live effective HUD aspect once per frame.
At 4:3, including Original HUD placement on a wider output, it leaves the
display list and needle matrix untouched. That avoids the scan, scratch copy,
rewrite and extra extended-GBI commands when the HUD anchors do not move.
The `hud_messages` test covers this bypass and switching back to a wider HUD.

The race HUD is emitted by a shared 2D dispatcher, not by one static draw call
per element. The dispatcher walks object lists and calls handlers indirectly.
The display-list cursor is passed through a guest-memory holder, and the
display list alternates between two buffers. Port code must use the holder and
must not assume that an absolute display-list address stays stable.

The widescreen HUD pass scans the emitted commands. It classifies rectangle
coordinates in the original 320-pixel space, then adds RT64 rectangle-alignment
and scissor commands around left- and right-anchored groups. It also identifies
the speedometer needle by its display-list marker and shifts the related
matrix. At 4:3 output, the adjustment is a no-op.

These rules are specific to this ROM and its current display-list layout. The
classification and matrix math have host tests. A change to the HUD pass must
keep the ROM evidence, the guest-memory cursor rules, and the test together.

### Full-screen overscan

The USA ROM's measured full-screen race viewport has scale x/y and
translation x/y of 640/480 and 640/480 in quarter-pixel units, covering 320 by
240 pixels. The scene
viewport, scissor, and background builder at `0x800227E4` (Japan Rev A:
`0x80023238`) adds 16-pixel horizontal and 8-pixel vertical insets, then
subtracts one more pixel at the lower scissor bounds. Its
`ED040020 004BC39C` command clips drawing to `(16,8)..(303,231)`.
The black framebuffer clear remains visible outside that rectangle. RT64
widens the projection but scales these margins with the output, making them
particularly noticeable on ultrawide screens. The original hardware motive
for these margins has not been established.

[aero_scene_scissor.c](../../src/aero_scene_scissor.c) is a whole-function
recovery of that builder. It keeps the original entry ABI and reconstructs
the clamp, `G_SETSCISSOR`, optional color-image clear, and `G_FILLRECT`
output rather than repairing commands after emission. For the measured
full-screen overscan descriptor it changes the scissor to `(0,0)..(320,240)`
with exclusive lower bounds. When the builder also emits a solid background
clear, the same case expands the fill rectangle to `(0,0)..(319,239)`;
fill-cycle lower bounds are inclusive. The original fill color is preserved.

Unexpected inputs, split-screen views, and custom crops keep bit-identical
ROM output. Camera matrices and viewport data do not change: the newly
exposed area shows additional world geometry at the existing scale. The
enhancement is enabled by default and needs no RT64 patch or aspect setting.
`AERO_SCENE_OVERSCAN=0` is the investigation kill switch and restores the
stock rectangles.

The `scene_scissor` regression test compares the recovered function with the
reference translation of the original ROM body. It calls both through
the original guest ABI, compares persistent memory and ordered
`osVirtualToPhysical` calls, and covers full-screen, split-screen,
custom-crop, clamped, wrapping, and deterministic bit-pattern descriptors.
ROM-derived output stays in the build directory.

### HUD pass contract

The current HUD pass uses the original 320-pixel coordinate space. A rectangle
with a right edge at or below 100 pixels pins left. A rectangle with a left
edge at or above 168 pixels pins right. The centre band stays in its original
position. The minimap has a separate 16-to-108 pixel box because its moving
craft marker can cross the normal left threshold.

The POSITION label at `(55,20)..(107,30)` extends past the general left
threshold. A separate top-strip box pins it left with the rank and competitor
count. All three retain their native offsets and share RT64's left origin,
so they stay together at every effective HUD aspect, including Original and
Clamp16x9 placement. The general left threshold stays at 100 pixels to avoid
moving unrelated centre elements. The label box allows two pixels of rounding
slack in each direction. The HUD classification and display-list tests cover
the label, neighbouring centre elements, and 4:3 through 32:9 placement.

The pass runs only for the race scene once the HUD has reached its stable
layout: race phase 3 or 7, or countdown phase 2 after countdown step 2. This
avoids moving the fade, ticker, READY banner, or other transitional rectangles.
The speedometer needle is not a rectangle. The pass identifies its static
display-list target at 0x800995C0 and shifts its model-view matrix instead.

The main 2D dispatcher at 0x80022408 is recovered in
[aero_hud_layers.c](../../src/aero_hud_layers.c). It calls handlers indirectly
and some handlers mix left and right elements: 0x80018EA0 draws the
temperature on the right and the speed on the left in one call. The dispatcher
therefore marks its whole command range for the pass rather than guessing an
element-specific call boundary. The cursor
holder is guest address 0x8016C508; its pointed-to display-list buffer changes
between frames. Port code must read and update the holder with N64Recomp
memory helpers.

Race announcements, intro banners, and championship result pages are recovered
in [aero_race_messages.c](../../src/aero_race_messages.c) and
[aero_race_intro.c](../../src/aero_race_intro.c). Each message records its
display-list range so that the pass keeps it together. The recording never
inserts commands while the function still owns its local cursor. In the
lap-time handler only the two announcement tails are recorded, because the
panel itself pins with the rest of the HUD. The championship range covers the
per-round pages and the points table together with their background and
scissor; the race scene stays active during that replay, so classifying its
rows by coordinate would split them.
Do not move a range or add a new renderer command without a matching
display-list test or capture.

## Local patch boundary

The [patch inventory](../../patches/README.md) lists each local RT64 and Plume
patch, its platform, and its purpose. It is the build inventory, not a list of
upstream proposals.

A game-specific display-list rule belongs in the port. A general interpolation
or viewport behavior needs a small renderer test and a proposal to RT64. A
toolchain compatibility patch should be removed when the pinned upstream
supports the same toolchain.

### Adreno compute-pipeline rejection

The Adreno 750 system Vulkan driver (driver version `0x802FA029`, Android 16)
returns `VK_ERROR_UNKNOWN` from `vkCreateComputePipelines` for a compute shader
that contains the 16-bit byte swap `((i << 8) & 0xFF00) | ((i >> 8) & 0xFF)`,
even though the SPIR-V is valid. The reduced reproducer is a compute shader
whose whole body is that expression; dropping either mask, changing the second
mask, or replacing the `|` with `^` or `+` makes the driver accept the same
pipeline, and the 32-bit swap is not affected.

Five RT64 compute pipelines hit this: the framebuffer change-detection and
writeback shaders built in `rt64_shader_library.cpp`, which reach the swap
through `EndianSwapUINT`. Plume's `VulkanComputePipeline` constructor logged the
failure and returned early, leaving the object's `VkPipeline` at
`VK_NULL_HANDLE`, and `NativeTarget::copyFromRAM` then passed that null handle
to the driver. The tombstone recorded SIGSEGV with fault address `0x8` inside
`qglinternal::vkCmdBindPipeline`, called from
`rt64_native_target.cpp:195`. A failed compute-pipeline creation is still only
logged, so a future rejected shader would present as a driver crash rather than
a clean startup failure.

[Patch 0023](../../patches/0023-rt64-adreno-endian-swap.patch) spells the swap
with XOR. The two masked fields occupy disjoint bit ranges, so the value is
identical on every driver, and the Adreno compiler accepts it.
`tests/test_shader_endian_swap.py` compiles the patched helper through dxc and
asserts that the rejected opcode is absent from the emitted SPIR-V.

## Renderer-specific failure modes

- If the RT64 device cannot start, run the headless path to separate host
  setup from game display-list production.
- If a shader fails to create a pipeline on one driver while the same build
  works elsewhere, reduce the shader to the smallest expression that driver
  rejects before changing the pipeline layout, the device features, or the
  queue setup.
- If a frame is empty, inspect the task's display-list pointer, ucode, and
  RDRAM contents before changing RT64.
- If a HUD element is misplaced, compare the original coordinates, the
  effective RT64 rectangle aspect, and the HUD gate. Do not move every
  display list as a shortcut.
- If a full-track capture differs, disable full_track and the draw-distance
  enhancement separately. These are two different interventions.
- If interpolation changes motion, compare game update cadence with VI
  presentation. A rendered intermediate frame is not a new game simulation.

The headless renderer has display-list census, dump, and framebuffer probes.
Their current switches are listed in [configuration](../configuration.md).
The local interpolation patch also accepts RT64_MATCH_DEBUG for diagnostic
logging; it is not an RT64 player setting.

The long-term architecture keeps ROM-specific behavior in named source
patches or code mods and keeps general renderer behavior in RT64. The current
custom patch stack is a transition point, not proof that every local change
belongs in the port.
