# ROM reference

This page records the supported ROM identities and their build boundaries.
Unless marked Japanese, the address tables below describe USA. It is a
developer reference. Players only need the short ROM note in
the [README](../../README.md).

## Accepted input

| Fact | Value |
| --- | --- |
| File name used by the build inputs | AeroGauge (USA).z64 |
| Size | 8 MiB |
| XXH3-64 | 89ea0690f3e22201 |
| CPU entrypoint | 0x80000400 |
| CPU text input range | ROM 0x1000 through 0x7F4BF, end exclusive at 0x7F4C0 |
| Symbol and recompiler inputs | aerogauge.syms.toml and aerogauge.us.toml |

The file name is part of the normal build path. A different path can be
passed to the program, but it must identify the same supported ROM. A file
that is the right size but has another dump identity is not enough evidence.

The hash above is part of the repository's build contract. Before accepting a
new dump or changing the hash, verify the algorithm and value with a small
independent tool and record the command and result in the pull request.

## Japanese Rev A

Japanese support runs the Japanese program and loads its own assets. It does
not replace names or audio in the USA image. Original Japanese Rev 0 is not
accepted. The regional build inputs and native hook boundaries are maintained
in [japan_rev_a.py](../../scripts/japan_rev_a.py).

| Fact | Japan Rev A |
| --- | --- |
| Normalized build filename | AeroGauge (Japan) (Rev A).z64 |
| Size | 8 MiB |
| Header country / revision bytes | 0x4A / 0x01 |
| XXH3-64 after normalization | d10125abf640077f |
| SHA-256 after normalization | 1abff752862450bbfd3cfbb75b1c217daa57f524bee65f14ae436519a615368a |
| CPU entrypoint / boot body | 0x80000400 / 0x80065DB0 |
| Recompiler section ROM range | 0x1000 through 0x7F24F, end exclusive 0x7F250 |
| RSP text / data ROM offsets | 0x7F0C0 / 0xC5700 |
| Game/save identifier | aerogauge.jp.rev_a |

The supplied `.n64` dump had header magic `37804012`: normalize adjacent byte
pairs, regardless of extension. The generator also accepts big-endian and
32-bit word-swapped dumps, then validates SHA-256 before writing inputs. The
runtime independently normalizes and validates XXH3-64. The hash was measured
with Python `xxhash.xxh3_64_hexdigest(Path(path).read_bytes())` on the normalized
file, and confirmed by successful runtime selection. USA produces
`89ea0690f3e22201` with the same command.

The RSP text (0xE1C bytes) is byte-identical to USA, as is the audio dispatch
data at the offsets above. Both regions therefore use the same generated
`aspMain` implementation. The CPU functions have separate names and overlay
tables. Region selection and overlay registration finish before starting game
threads; only the selected table is registered. SDK replacements are shared.

Important native data boundaries, all guest big-endian values accessed through
N64Recomp memory helpers on their existing game/frame boundaries:

| Owner / field | USA | Japan Rev A |
| --- | --- | --- |
| Scene / requested scene / phase | 0x8013FF80 / 84 / 88 | 0x8013D000 / 04 / 08 |
| Race parameter block | 0x8013FF90 | 0x8013D010 |
| Race countdown step | 0x8013FF38 | 0x8013CFB8 |
| Course pointer / course rows | 0x8013FF44 / 0x8008B290 | 0x8013CFC4 / 0x8008AE40 |
| HUD display-list cursor holder | 0x8016C508 | 0x80169508 |
| Scene background color | 0x8019DDFC | 0x8019ADFC |
| Race time anchor (u64) | 0x8016C4F0 | 0x801694F0 |
| P1 buttons (u16) | 0x8010CAB2 | 0x80109BA2 |
| Car array / record stride | 0x8013FFB0 / 0x20A0 | 0x8013D030 / 0x2094 |
| Car render node / root mesh offset | +0x498 / +0x544 | +0x48C / +0x538 |

These are not related by one relocation delta. Matching load/store instructions,
SDK call sites, and the actual generated-function tests establish the mappings.
Rev A's car visibility routine publishes only the primary camera node array;
USA additionally publishes a secondary array. Car controls, heat, and turbo
fields used by the port retain their offsets.

The first six course rows are byte-identical. The Bikini Island visibility
exceptions retain display-list addresses 0x803903B8 and 0x80396070; their section
entries occur at ROM 0x2D32F4 and 0x2D347C in Rev A. Node layout and registration
helpers retain their calling contract, with regional function addresses.

Rev A's intro ticker uses `230 - min(2 * frame, 500)`, while USA uses
`max(230 - 3 * frame, -500)`. The recovered ticker keeps the Japanese timing.

EEPROM, Controller Pak, imported-ROM cache, and default developer save-state
paths are separate per region. The v2 save-state header uses the previously
reserved word as a region tag (USA 0, Japan Rev A 1), preserving old USA files
and rejecting cross-region loads before touching RDRAM. Graphics and input
preferences remain shared. See [Testing](../testing.md) for the regional checks.

## Address conversion

The current ROM layout uses this conversion for CPU code:

~~~text
ROM offset = virtual address - 0x80000400 + 0x1000
virtual address = ROM offset - 0x1000 + 0x80000400
~~~

The conversion is valid for this image's contiguous code section. It is not a
general N64 rule for every asset or every ROM.

The entry trampoline at 0x80000400 transfers to the boot body at
0x800653F0. The symbol generator keeps both the trampoline and the boot body
as explicit inputs because the trampoline is part of the program's startup
contract.

## Audio microcode

The generated audio input describes the aspMain RSP microcode:

| Fact | Value |
| --- | --- |
| Text ROM offset | 0x7F330 |
| Text size | 0xE1C |
| RSP text address | 0x04001080 |
| ucode data ROM offset | 0xC8610 |
| Generated output | src/aspMain.cpp |

The table of indirect branch targets in aspMain.us.toml is part of the same
ROM-derived input. Do not edit the generated C++ output to repair an audio
problem. Check the ROM, the TOML input, and the RSPRecomp output together.
The [audio reference](audio.md) describes the runtime path.

## Audio scheduling

The game uses the stock libultra scheduler and audio manager. The USA
addresses below are disassembled from the ROM; Japan Rev A has the same
OSSched layout.

| Fact | USA | Japan Rev A |
| --- | --- | --- |
| OSSched object (a0 of osCreateScheduler) | 0x801A8868 | |
| Scheduler command queue pointer | 0x801AAAF0 | |
| `__scAppendList` (sets doAudio for an audio task) | func_800650D8 | |
| `__scSchedule` (starts the audio head, clears doAudio) | func_80065240 | 0x80065BE8 |
| `__scHandleRetrace` / `__scHandleRSP` | func_80064D40 / func_80064E60 | |
| Audio thread loop (retrace and done messages, queue 0x8010A358) | func_80001A54 | |
| Audio frame builder (osAiSetNextBuffer, osAiGetLength, task post) | func_80001CA0 | |
| alAudioFrame (160-sample chunks) | func_80068138 | |

OSSched offsets: audio list head +0x264, graphics list head +0x268, audio
list tail +0x26C, current RSP task +0x274, current RDP task +0x278, frame
count +0x27C, doAudio +0x280. The audio thread keeps three frame records but
two command lists (index 0x8007F55C toggles each frame), so a posted audio
task must start before the thread builds two more frames. The
[audio reference](audio.md#scheduler-audio-backlog) describes the port's
recovery when it does not.

## Scene and frame words

These words are used by recovered functions, port seams, and probes. They are meaningful only
for the accepted image and its current memory layout.

| Address | Meaning used by the port |
| --- | --- |
| 0x8013FF80 | Current scene |
| 0x8013FF84 | Requested scene |
| 0x8013FF88 | Scene-local phase |
| 0x8013FF8C | Scene transition or exit request |
| 0x8013FF90 | Race parameter block |
| 0x8013FF9B | Current track byte |
| 0x8013FF44 | Pointer to the current course's object table |
| 0x8016C508 | Current display-list write-cursor holder |
| 0x8016C4F0 | Time anchor repaired by the save-state path |

The first six scene and race words are read by the warp, HUD, full-track, and
save-state paths. They are not a stable public API. A change to the ROM or
the surrounding game code requires fresh evidence.

The race parameter block at 0x8013FF90 has these fields used by the port:

| Offset | Meaning |
| --- | --- |
| +0x00 | Race mode: 4 for a menu-launched race, 7 for an attract demo |
| +0x04 | Course group used by the game's record and music tables |
| +0x05 / +0x06 | Player 1 and Player 2 craft numbers |
| +0x0B | Track index, 0 through 5 |
| +0x1A | Initialization flag set by the scene manager |

The scene driver copies the requested scene into the current scene before it
runs the scene handler. Race setup must therefore publish the race parameters
and request the scene through the game's own transition path. A port seam must
not jump directly into a race runner while its loader is still active.

## Game data used by the port

The port relies on these ROM-specific game boundaries:

| Address or function | Meaning |
| --- | --- |
| 0x8013FF80, 0x8013FF84, 0x8013FF88 | Current scene, requested scene, and scene phase |
| 0x8013FF8C | Requested transition phase |
| 0x8013FF90 | Race setup block |
| 0x8013FF9B | Current track number |
| 0x8013FF44 | Pointer to the current course object table |
| 0x8016C508 | Display-list cursor holder used by the 2D HUD |
| 0x8016C4F0 | Runtime clock anchor rebased by save-state loading |
| 0x8008B290 + track * 0x14 | Course visibility and display-list row |
| 0x8005C750 | Player 1 vehicle input callback |

The race scene is scene 5. Its phase values include setup, countdown, and
playing. The course row describes a three-zone visibility window. Full-course
geometry bypasses that window by building synthetic display lists in the
reserved guest range 0x80700000 through 0x807FFFFF. See the guest-memory
boundary in [Architecture](../architecture.md).

## Developer race warp evidence

The developer warp is a narrow replay of the ROM's own menu race launch, not
an independent scene jump. A request is published by the SDL side and consumed
on the game thread at the scene-driver boundary. It is held while the race
parameter block is uninitialized, while a scene transition is in flight, or
for the first 30 settled ticks of a scene. A race scene first receives the
ROM's own exit transition; an attract scene first receives its interrupt
transition toward the title. Direct boot-to-race transition is deliberately
rejected because the generic scene runner's one-time initialization has not
run.

The accepted launch stores follow the menu order: game mode 0, race mode 4,
menu byte `+0x0C`, optional player craft and duplicate colour, track, course
group, the menu-confirm latch words, the per-track data
pointer, a cleared current-course table pointer, entry phase 6, and requested
scene 5. Tracks 0 through 3 use course group 1; tracks 4 and 5 use group 2.
Group 0 indexes an empty record/ghost blob row and must not be used for a real
warp.

The menu scene normally invokes the record/ghost loader at USA `0x80036C54`
(Japan Rev A `0x80037838`) through the sound director. Because a warp skips
the menu scene, the warp seam invokes that same loader once after the race and
group stores are in place. The loader copies the course's default-record row
and performs the replay-blob DMA only when the resolved blob ID is nonzero.
Race music does not depend on this preload; it is posted by the race scene's
own music director.

These addresses and stores are ROM-versioned evidence, not a generalized
scene API. The warp host test exercises the gating and store order against
synthetic RDRAM in both regional layouts.

## Native entry points

These are the ROM functions currently replaced by port source. They are
evidence for this port, not a portable API for another ROM. The generated
configuration contains no instruction hooks; see
[dispatch without hooks](../decompilation.md#dispatch-without-hooks).

| USA | Japan Rev A | Function | Port owner |
| --- | --- | --- | --- |
| 0x80007538 | 0x80007980 | Car visibility and detail selection | aero_car_lod.c |
| 0x8000D708 | 0x8000DDA0 | Race-intro ticker | aero_race_intro.c |
| 0x8000D97C | 0x8000E144 | Race-intro banner | aero_race_intro.c |
| 0x80015C8C | 0x800165FC | Per-frame scene driver | aero_scene_frame.c |
| 0x800191FC | 0x80019C94 | Race-intro and results overlay dispatcher | aero_race_intro.c |
| 0x80019508 | 0x80019FB4 | TIME OVER, GAME OVER, RETIRE, and TIME UP | aero_race_messages.c |
| 0x8001A020 | 0x8001AA6C | Lap-time panel and lap announcements | aero_race_messages.c |
| 0x8001AB94 | 0x8001B628 | Race announcement sprite | aero_race_messages.c |
| 0x8001AC64 | 0x8001B6FC | WRONG WAY text and arrow | aero_race_messages.c |
| 0x8001C030 | 0x8001C7C0 | Championship per-round pages and points table | aero_race_messages.c |
| 0x8001CF48 | 0x8001D720 | Race order and rank changes | aero_standings.c |
| 0x80022408 | 0x80022E38 | Main 2D display-list dispatcher | aero_hud_layers.c |
| 0x800227E4 | 0x80023238 | Scene viewport, scissor, and background builder | aero_scene_scissor.c |
| 0x80058114 | 0x80058308 | Per-car race update | aero_car_update.c |
| 0x8005A034 | 0x8005A38C | Car model rebuild | aero_car_lod.c |
| 0x8005A2D4 | 0x8005A660 | Car part animation | aero_car_lod.c |
| 0x8005C750 | 0x8005CCD0 | Player 1 vehicle-input callback | aero_vehicle_input.c |
| 0x8005C878 | 0x8005CDF4 | Player 2 vehicle-input callback | aero_vehicle_input.c |
| 0x80065240 | 0x80065BE8 | libultra `__scSchedule` | aero_rcp_schedule.c |
| 0x8006BA60 | 0x8006C820 | guPerspectiveF, called by the projection sites | Draw-distance replacement |
| 0x80007150 | 0x8000757C | Course section registrar using the three-zone visibility row | Full-track section path |
| 0x80007310 | 0x80007758 | Course object registrar using the current course table | Full-track object path |
| 0x800742F0 | 0x8006C234 | Controller Pak status query | aero_pak.cpp |
| 0x80075290 | 0x80075260 | 32-byte Controller Pak block read | aero_pak.cpp |
| 0x80077260 | 0x80077FE0 | 32-byte Controller Pak block write | aero_pak.cpp |

`NATIVE_REPLACEMENTS`, `NATIVE_NAMES`, and `LIBULTRA_NAMES` in
scripts/gen_syms_toml.py record these routes. A route is not complete until its
guest-memory assumptions, thread boundary, failure behavior, and focused test
are recorded.

### Port seams

Recovered functions call port behavior at the points below. The calls are
declared in [aero_port_seams.h](../../src/aero_port_seams.h) and all run on the
thread that owns the calling function. The order in the table is the call order
and is asserted by `rom_equivalence_us` and `rom_equivalence_jp`.

| Function | Point | Seam |
| --- | --- | --- |
| Scene driver | Entry, before the requested scene is consumed | Haptics frame, then developer warp, then developer save state |
| 2D dispatcher | Entry, and after every handler has appended commands | Widescreen HUD scan begin and frame end |
| Announcement, wrong way, outcome, results | Entry, and after the final cursor store | Message range begin and end |
| Lap times | Start of each announcement tail (final lap or laps left; time-trial lap time), and the common exit | Message range begin and end |
| Vehicle input | After the semantic mapper at 0x8005C9E4 has run | Easy Turbo and Boost Start |
| Car update | After the collision damage is stored at car+0x24, before accumulation | Haptics, then damage protection |
| Standings | After sorting, before unique ranks are assigned | Standings protection |
| `__scSchedule` | Entry | Audio backlog recovery |

The scene driver at 0x80015C8C runs every frame in every scene and dispatches
through the ten-entry table at 0x800969C0. The function at 0x80015FD0 is only
the race runner, case 5 of that table, so a frame seam there would go silent in
other scenes.

The vehicle-input seam reads the semantic controls at car+0x40, which keeps
custom bindings working. Race Turbo reads the raw R button from the player's
own pad block so the drift action is never consumed.

## Course and display-list facts

The current course reference derives course rows from
0x8008B290, with a 0x14-byte stride per track. The original course code uses a
three-zone visibility row. The native full-track path builds synthetic display
lists in the reserved guest range 0x80700000 through 0x807FFFFF and links them
into game-owned node lists. See the
[full-track architecture section](../architecture.md#guest-memory-writes-are-transitional).

Each course row also supplies a section-to-zone map, a table of three visible
zones for each current zone, an object-list table, and section display-list
groups. Section groups use 8-byte entries containing a display-list address and
two render flags. Object entries use a 0x28-byte stride and may include a
one-shot node initializer. The original registrars use those callbacks and
the 47 usable slots in each 48-slot node arena.

The section-group/object-table adjacency does not derive a valid zone count
for Chinatown or Chinatown Jam. A fresh-boot USA RDRAM capture and a walk of
the course's own three-zone visibility rows reach 28 zones for Chinatown:
0..5 and 10..31. Chinatown Jam reaches all 33 zones, 0..32. The fallback must
retain the actual zone IDs for both registrars; treating its count as a
consecutive range drops Chinatown's zones 28..31. Zone 29 contains 28 instances
of lantern display list `0x803FB648` and the floor display list `0x803FB3A0`.
These are object entries, rather than section display lists.

The same captures contain 123 type-0/8 objects for Chinatown and 150 for
Chinatown Jam. Each full-track object list now has 128 side slots in addition
to the original 47, so the late-course objects fit. The side arenas remain
inside the reserved 0x80700000..0x807FFFFF range, ahead of the two synthetic-DL
banks. The [registration test](../../tests/test_full_track_registration.cpp)
exercises sparse zone IDs, the 150-object case, and repeated registration at
the native ROM-helper boundary with synthetic data in both regional layouts.
The zone IDs, object counts, and display-list addresses above were measured
from the USA ROM; the host test does not establish Japanese course visuals.

Most enclosed course shells carry the ROM's hw4 bit 0x10 and must remain PVS
gated when full-track mode is enabled. The policy also gates two unflagged
Bikini Island entries and the overlapping Chinatown/Chinatown Jam wall tops.
The Chinatown tops use different display-list addresses in USA and Japan Rev A;
see [the renderer reference](renderer.md#overlapping-chinatown-roads).
Keep their exact display-list addresses in
[the policy header](../../src/aero_full_track_policy.h) and its
[host test](../../tests/test_full_track_policy.cpp), rather than copying the
exceptions into unrelated code.

The 2D HUD code uses quarter-pixel display-list coordinates. Its current
classification bounds are recorded in the
[HUD source header](../../src/aero_hud_widescreen.h) and tested by
the [HUD host test](../../tests/test_hud_shift_scale.c).

## Car detail and distance visibility

Static disassembly of the supported USA ROM identifies two car detail paths
and a separate distance rejection. These findings have not yet been validated
with an in-game capture of a maximum-detail modification.

`func_80007538`, called by the camera update at `0x800063B4`, walks the
cars at `0x8013FFB0` with stride `0x20A0`; the count is the unsigned byte at
`0x8013FC91`. It measures the distance between the car's render position
at `car+0x4D0` and the camera eye at `camera+0xC4`.
`func_80024240` returns the vector length and normalizes the vector in place.
These are render-coordinate units: `func_8000908C` scales camera positions
by five, and `func_80059DB0` does the same for car positions.

| Condition | ROM behavior | Evidence |
| --- | --- | --- |
| Distance greater than 750 | Reject the car for this camera | Compare at `0x80007648`; float 750 at `0x800951B4` |
| Distance less than 10 | Reject the car for this camera | Compare at `0x80007658` |
| Normalized camera-forward dot car-direction less than 0.5 | Reject the car for this camera | Compare at `0x80007690` |
| Otherwise, distance greater than 150 | Set bit `0x01` in byte `car+0x00` to select distant detail | Compare at `0x800076DC` |
| Otherwise, distance at most 150 | Clear that detail bit | Path at `0x80007710` |

The near and angle checks are independent of the far-distance check. Rejection
sets bit `0x04` in byte `car+0x00` and publishes null entries in the camera's
node-pointer array at `camera+0x1B8`. Acceptance clears that bit and publishes
`car+0x498` and `car+0x1E78`. Changing only the projection cannot restore these
missing entries. The 150 and 750 thresholds correspond to 30 and 150 units
in the unscaled position coordinates, respectively; they are not metres.

A detail-bit transition also sets bit `0x80` in byte `car+0x01`.
`func_8005A034`, called at `0x800587F8` in the car update, checks this rebuild
bit before updating model nodes, then clears it. Its detail selection uses:

| Data | Near detail | Distant detail |
| --- | --- | --- |
| Part display-list pointer table | `0x8008F728` | `0x8008F7A4` |
| Part transform table | `0x80098330` | `0x800984A4` |
| Root material pointer table | `0x8008F820` | `0x8008F910` |

Race-mode byte `0x8013FF90 == 5` bypasses the distance-based detail update
and forces the distant path in the model selector. This is a race-mode byte,
not the scene word at `0x8013FF80`. `func_8005A2D4` also selects part transforms
using the detail bit and this mode override (see `0x8005A348`). A maximum-detail
implementation must keep mesh and animated-part transform selection consistent.

The game-thread implementations in [aero_car_lod.c](../../src/aero_car_lod.c)
take the original camera or car pointer at each function entry. Rev A's
corresponding entries are `0x80007980`, `0x8005A38C`, and `0x8005A660`.
Rev A publishes only the primary node pointer, sets bit `0x02` when rejecting
the camera's own car, and clears both rejection bits on acceptance. Its car
render block starts at `+0x48C`, 12 bytes earlier than in USA.

Animation takes a car pointer in `a0` and returns through guest memory. The
call at USA `0x8005A2EC` steps the float at `car+0x64` toward `car+0x5C`
using divisor 5. The signed result of `-(car+0x64)/20`, using the float
stored at that offset, and the craft byte at `+0x09` select float writes
at `+0x59C` and `+0x654`, plus `+0x70C` and `+0x7C4` for craft 3.
The matrix routine at `0x80020B68` receives `car+0x550` and `car+0x608`
on every path, with two additional calls at `car+0x6C0` and
`car+0x778` for craft 3. Rev A follows the same contract with the
12-byte render-block shift and helpers at `0x80026130` and `0x8002152C`.

**Full detail on distant craft** skips the 750-unit cutoff and distance detail selection
while retaining near and angular rejection. Model rebuild and animation share
the same near/distant selection. The model checks the installed root mesh
against that selection so a toggle or save-state restore can correct stale
meshes immediately, including a return to mode-5 distant detail. The UI
publishes the atomic setting, persisted as `force_full_lod` in graphics.json
(default false). `AERO_FORCE_FULL_LOD=0/1` overrides it.

The `car_lod` and `car_lod_jp` tests compare guest car and camera records
against the ROM bodies and exercise the setting with live entry dispatch.
Both regions protect all three entries from mod replacement. The tests use
synthetic records. Visual acceptance and performance require in-game checks.

## How to use an address

Before adding a native replacement or port seam:

1. identify the ROM version and hash;
2. show the bytes or live-memory observation that gives the address meaning;
3. identify the game thread and frame phase that owns the access;
4. use the N64Recomp memory helpers for guest values; and
5. add a focused test or capture that would fail if the address moved.

If the address is uncertain, open a regular issue. An address copied from a
comment or another port is a lead, not proof.
