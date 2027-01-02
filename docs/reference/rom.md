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
| CPU entrypoint | 0x80000400 (aero_start_program) |
| CPU text input range | ROM 0x1000 through 0x7C9FF, end exclusive at 0x7CA00; RSP microcode follows |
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
| Recompiler section ROM range | 0x1000 through 0x7C78F, end exclusive 0x7C790; RSP microcode follows |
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
| +0x00 | Race mode, `RACE_MODE_*` |
| +0x02 (s16) | Length of a demo in seconds |
| +0x04 | Difficulty: novice, intermediate, or expert |
| +0x05 / +0x06 | Player 1 and Player 2 craft numbers |
| +0x07 / +0x08 | Player 1 and Player 2 paint |
| +0x09 | Start position |
| +0x0A | Unknown: set to 8, with no reader found in the USA ROM |
| +0x0B | Track index, 0 through 5 |
| +0x0C | Place needed to qualify; written but never read |
| +0x10 / +0x14 | Player 1 and Player 2 control assignments |
| +0x18 | Endless laps |
| +0x19 | Ghost source |
| +0x1A | Handicap |

`src/aero_race_layout.h` names these fields as `SETUP_*` and their values.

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
reserved guest range 0x80700000 through 0x8077FFFF. See the guest-memory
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

### Race lifecycle

[aero_scene_lifecycle.c](../../src/aero_scene_lifecycle.c) owns the race runner
and the phase changes it drives. The phase word is the current state, and the
transition word is the requested one. The runner enters a new phase whenever
they differ, before it runs that frame's work.

| Phase | Entry action |
| --- | --- |
| 1 setup | Runs race setup, then requests phase 2 |
| 2 countdown | Calls USA 0x80017454 |
| 3 racing | Moves every car still in control mode 0 to control mode 1 |
| 4 paused | Outside versus mode, clears word +0xF0 of the first player camera |
| 5 finished | Starts a 200-frame wait once, then clears the countdown and the finish flags |
| 6 exit | Starts the 30-frame fade-out |
| 7 leave | Starts the fade-out unless a demo was interrupted |

Start pauses only while phase and transition are both 3, the countdown is over,
that player has no outcome, and the eight-frame cooldown has expired. Player 2
can pause only in versus mode (race mode 5). In race modes 6 through 8, Start or
A interrupts a demo by clearing the halfword at +0x02 of the race parameter
block. The pause helper swaps the transition with a saved phase, so the same
call pauses and resumes.

Setup removes the game's frame-message client from the scheduler, builds the
course, cars, HUD, and cameras, then adds the client again. USA calls 0x8001BAD4 when a
time trial finishes; Japan Rev A has no such call. The warp seam still performs
the menu's launch stores itself, because the menu code that owns them has not
been recovered.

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
| 0x800062A0 | 0x80006580 | Camera course attachment | aero_course_registry.c |
| 0x8000631C | 0x80006604 | Per-frame camera course update | aero_course_registry.c |
| 0x80007150 | 0x8000757C | Course section registrar | aero_course_registry.c |
| 0x80007310 | 0x80007758 | Course object registrar | aero_course_registry.c |
| 0x80007538 | 0x80007980 | Car visibility and detail selection | aero_car_lod.c |
| 0x800077B4 | 0x80007C38 | Section node registration | aero_course_registry.c |
| 0x800078A8 | 0x80007D38 | Empty section list reset | aero_course_registry.c |
| 0x8000791C | 0x80007DA8 | Object node registration | aero_course_registry.c |
| 0x8000D708 | 0x8000DDA0 | Race-intro ticker | aero_race_intro.c |
| 0x8000D97C | 0x8000E144 | Race-intro banner | aero_race_intro.c |
| 0x80010628 | 0x80010B8C | Car gauge publication | aero_vehicle_controls.c |
| 0x80015C8C | 0x800165FC | Per-frame scene driver | aero_scene_frame.c |
| 0x80015D70 | 0x800166E4 | Race-scene overlay loader | aero_scene_lifecycle.c |
| 0x80015F2C | 0x800168A0 | Common asset loader | aero_scene_lifecycle.c |
| 0x80015FD0 | 0x80016940 | Race-scene runner | aero_scene_lifecycle.c |
| 0x80016238 | 0x80016BCC | Race time split into minutes, seconds, and milliseconds | aero_scene_lifecycle.c |
| 0x800162C0 | 0x80016C58 | Race phase entry | aero_scene_lifecycle.c |
| 0x80016B58 | 0x80017500 | Phase and saved-phase swap | aero_scene_lifecycle.c |
| 0x80016B7C | 0x80017524 | Race setup | aero_scene_lifecycle.c |
| 0x80018EA0 | 0x80019930 | Layer pause, demo, and fade overlays | aero_render_nodes.c |
| 0x800191FC | 0x80019C94 | Race-intro and results overlay dispatcher | aero_race_intro.c |
| 0x80019508 | 0x80019FB4 | TIME OVER, GAME OVER, RETIRE, and TIME UP | aero_race_messages.c |
| 0x8001A020 | 0x8001AA6C | Lap-time panel and lap announcements | aero_race_messages.c |
| 0x8001AB94 | 0x8001B628 | Race announcement sprite | aero_race_messages.c |
| 0x8001AC64 | 0x8001B6FC | WRONG WAY text and arrow | aero_race_messages.c |
| 0x8001C030 | 0x8001C7C0 | Championship per-round pages and points table | aero_race_messages.c |
| 0x8001CF48 | 0x8001D720 | Race order and rank changes | aero_standings.c |
| 0x8001E4E0 | 0x8001ED60 | Frame record and video initialization | aero_frame_render.c |
| 0x8001E540 | 0x8001EDC0 | Frame resource selection and submission | aero_frame_render.c |
| 0x8001E8D8 | 0x8001F178 | Frame arena setup and scene render dispatch | aero_frame_render.c |
| 0x8001EB1C | 0x8001F3C8 | Graphics task packaging | aero_frame_render.c |
| 0x8001EC78 | 0x8001F524 | Depth and color buffer clear | aero_frame_render.c |
| 0x8001F150 | 0x8001F9F0 | Segment table store | aero_frame_render.c |
| 0x8001F174 | 0x8001FA14 | Display-list prologue | aero_frame_render.c |
| 0x8001F2BC | 0x8001FB5C | Display-list epilogue | aero_frame_render.c |
| 0x8001F2E8 | 0x8001FB88 | Clip-ratio commands | aero_frame_render.c |
| 0x800204E0 | 0x80020E30 | Render-node initialization | aero_course_registry.c |
| 0x80020504 | 0x80020E54 | Render-node reset | aero_course_registry.c |
| 0x80020EA8 | 0x80021888 | Primitive color comparison | aero_render_nodes.c |
| 0x80021674 | 0x80022064 | Material selection | aero_render_nodes.c |
| 0x800216E0 | 0x800220D8 | Material geometry mode | aero_render_nodes.c |
| 0x800222C0 | 0x80022CE0 | Projection, matrix, and light preparation | aero_render_nodes.c |
| 0x80022408 | 0x80022E38 | Main 2D display-list dispatcher | aero_hud_layers.c |
| 0x800226AC | 0x800230F4 | Render-node matrix walk | aero_render_nodes.c |
| 0x80022788 | 0x800231DC | Layer viewport record | aero_render_nodes.c |
| 0x800227E4 | 0x80023238 | Scene viewport, scissor, and background builder | aero_scene_scissor.c |
| 0x80022B40 | 0x800235FC | Billboard orientation | aero_render_nodes.c |
| 0x80022C30 | 0x80023700 | Render-node display-list walk | aero_render_nodes.c |
| 0x80022FD0 | 0x80023ADC | Billboard matrix | aero_render_nodes.c |
| 0x80058114 | 0x80058308 | Per-car race update | aero_car_update.c |
| 0x8005A034 | 0x8005A38C | Car model rebuild | aero_car_lod.c |
| 0x8005A2D4 | 0x8005A660 | Car part animation | aero_car_lod.c |
| 0x8005C750 | 0x8005CCD0 | Player 1 vehicle-input callback | aero_vehicle_input.c |
| 0x8005C878 | 0x8005CDF4 | Player 2 vehicle-input callback | aero_vehicle_input.c |
| 0x8005C9E4 | 0x8005CF60 | Semantic control mapper | aero_vehicle_controls.c |
| 0x8005CB50 | 0x8005D0E4 | Steering stick step | aero_vehicle_controls.c |
| 0x8005CC48 | 0x8005D228 | Pitch stick step | aero_vehicle_controls.c |
| 0x8005CD40 | 0x8005D36C | Countdown control mode | aero_vehicle_controls.c |
| 0x8005CED4 | 0x8005D520 | Race control mode | aero_vehicle_controls.c |
| 0x8005D04C | 0x8005D6A8 | Finished control mode | aero_vehicle_controls.c |
| 0x8005D14C | 0x8005D7BC | Wrecked control mode | aero_vehicle_controls.c |
| 0x80065240 | 0x80065BE8 | libultra `__scSchedule` | aero_rcp_schedule.c |
| 0x8006BA60 | 0x8006C820 | guPerspectiveF, called by the projection sites | Draw-distance replacement |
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
| Course section registrar | Entry | Full-track sections; nonzero means the enhancement registered them and the retail walk is skipped |
| Course object registrar | After the course table is known to be loaded | Full-track objects, with the same return rule |

The optional presentation and race features use the functions below. All of them
run on the game thread, read their settings when called, and leave the retail
result unchanged while the setting has its default value.

| Function | Point | Seam and guest state it touches |
| --- | --- | --- |
| Camera matrices | Around the retail camera build | Field of view, lean, shake and look-behind in `aero_camera_effects.c`. Changes the camera record, then restores the retail values after the build |
| Chase camera | Eye position | Distance and height factors; writes nothing |
| Scene camera setup | After the projection is built | Mirror mode negates the horizontal axis of the projection |
| Race setup | Lap count and time limit | Custom lap count; limits scale with the length |
| Race clock and results | Lap table writes | Races longer than the original table shift older laps out before writing, so no write leaves the racer record |
| Scene lifecycle | Race entry and each race update | Skipped qualifying, quick restart, the menu freeze, and mirror mode's per-race latch |
| Vehicle input | After the semantic mapper | Auto-accelerate and trigger-to-button rules change car+0x40 before the control modes read it |
| Vehicle steering | Stick value | Mirror mode negates it |
| Car physics | Thrust and brake force | Partial pedal amounts scale the target thrust and the brake weight |
| Course lighting | Scene fog call | Haze replaces the near and far values and rewrites the scene fog record |
| Layer drawing | After the course camera, before the race display | Post-processing appends one display-list command |
| Sequence and sound players | Volume calls | Volume buses scale the value; music packs replace it with zero |
| Craft page and course records | Unlock checks | Unlock everything answers yes without writing the save |

The scene driver at 0x80015C8C runs every frame in every scene and dispatches
through the ten-entry table at 0x800969C0. The function at 0x80015FD0 is only
the race runner, case 5 of that table, so a frame seam there would go silent in
other scenes.

The vehicle-input seam reads the semantic controls at car+0x40, which keeps
custom bindings working. Race Turbo reads the raw R button from the player's
own pad block so the drift action is never consumed.

### Vehicle controls

[aero_vehicle_controls.c](../../src/aero_vehicle_controls.c) owns the mapper that
writes the semantic controls and the four control modes that read them. The mode
byte at car+0x02 selects countdown, race, finished, or wrecked through the input
callbacks.

| Field | Meaning |
| --- | --- |
| car+0x40 bits 15..12 | Accelerate, brake, drift, air brake |
| car+0x40 bits 11..6 | Steering plus 20 |
| car+0x40 bits 5..0 | Pitch plus 20 |
| car+0x57 / +0x5A | Accelerate and air-brake state |
| car+0x58 / +0x59 | Frames brake and drift have been held, up to 60 and 10 |
| car+0x5C / +0x60 | Steering and pitch as floats, -20 through 20 |
| car+0x7C / +0x22C / +0x2C | Speed, heat, and damage shown by the gauges |

The control settings hold one byte that keeps the pitch direction, then
accelerate, brake, and drift button masks at +0x02, +0x04, and +0x06. The mapper
does not write the air-brake bit. A stick value is divided by 2.5 and limited to
20; the stored value moves toward it by 2.5 per frame, truncated toward zero.
Releasing the stick or crossing the center stores zero immediately.

## Course and display-list facts

The current course reference derives course rows from
0x8008B290, with a 0x14-byte stride per track. The original course code uses a
three-zone visibility row. The native full-track path builds synthetic display
lists in the reserved guest range 0x80700000 through 0x8077FFFF and links them
into game-owned node lists. See the
[full-track architecture section](../architecture.md#guest-memory-writes-are-transitional).

Each course row also supplies a section-to-zone map, a table of three visible
zones for each current zone, an object-list table, and section display-list
groups. Section groups use 8-byte entries containing a display-list address and
two render flags. Object entries use a 0x28-byte stride and may include a
one-shot node initializer. The original registrars use those callbacks and
the node lists of the camera's view. Each list has 60 initialized nodes; the
full-course path hands the original registrar only the first 48 and links its own
nodes after them.

### Retail registration contract

[aero_course_registry.c](../../src/aero_course_registry.c) owns the retail
behavior in both regions. It contains no full-course policy: the enhancement in
[aero_full_track.cpp](../../src/aero_full_track.cpp) is reached only through the
two registrar seams above.

| Record | Fields |
| --- | --- |
| Course row (stride 0x14) | +0x00 waypoint-to-zone bytes, +0x04 three visible zones per zone, +0x10 section-group pointer per zone |
| Camera | +0x08 view pointer |
| View | +0x00 waypoint array, +0x04 waypoint index (u16), +0x08 current waypoint (stride 0x8C), node lists below |
| Section entry (stride 0x08) | +0x00 display list, +0x04 flags (u16), +0x06 light-palette index (u16) |
| Object entry (stride 0x28) | +0x00 display list, +0x04 flags (u16), +0x20 initializer or zero, +0x26 light-palette index (u16) |

A zero display list ends a section or object list. Flag bits 0 through 3 select
the type; bit 4 adds 0x100 to the node material.

| Type | Material | Section list | Object list |
| --- | --- | --- | --- |
| 0 | 0x18D0 | view+0xC4 | view+0x5704 |
| 8 | 0x18E4 | view+0xC4 | view+0x5704 |
| 1 | 0x18E2 | view+0x2BE4 | view+0xAD44 |
| 2 | 0x18E1 | not registered | view+0x8224 |
| 4 | 0x18E3 | not registered | view+0x8224 |

Section counters start at zero, and an empty list is reset with a 0.5 scale
matrix. Object counters start at one because slot 0 is a list head, and a list
that ends at one resets slot 1. The return value is the sum of the counters.
Neither registrar checks the arena bounds. The node helpers leave the material
as leftover stack contents for a type outside the table, and the registrars never
pass one.

The per-frame camera update registers sections only when the current waypoint
changed, but registers objects every frame. The two latest totals are stored at
USA 0x8010CA30 and Japan Rev A 0x80109B20.

### Course waypoints and the steering route

COURSE_ROUTES points to one table per course that steers the computer drivers.
It is not the course's centerline: a record's next index can skip corners
(Chinatown 59 to 70), repeat itself (Canyon Rush 82 to 82) or miss the start
line (Neo Speed Way 121 to 122). The waypoint records' next, previous and branch
links do follow the whole circuit, but Chinatown Jam drives some lanes from next
to previous. [aero_hud_capture.c](../../src/aero_hud_capture.c) traces the map
through those links and uses the steering route only to choose between them.

### Render node

Nodes are 0xB8 bytes. [aero_render_nodes.c](../../src/aero_render_nodes.c) builds
their matrices and then walks them to append commands.

| Offset | Meaning |
| --- | --- |
| +0x00 | Handler pointer |
| +0x04 (u16) | 0x01 select the material, 0x02 has a matrix, 0x04 set by the registrars, 0x10 own primitive color, 0x20 call the texture generator at 0x800230C8, 0x100 hidden |
| +0x06 (u16) | Material |
| +0x08 (u8) | Billboard: 1 faces the camera, 4 turns only around the vertical axis |
| +0x09 / +0x0A (s8) | Fog and light indices; negative means unchanged |
| +0x34 | Primitive color, four bytes |
| +0x38 / +0x44 / +0x50 | Translation, rotation, and scale |
| +0x5C / +0x9C | Local matrix and the published matrix pointer |
| +0xA0 / +0xA4 / +0xA8 | Child, next sibling, and next root |
| +0xAC / +0xB0 / +0xB4 | Up to three display lists |

A hidden node skips its own commands and children but not its siblings. The
walker keeps the last material, color, and light in the HUD state block
(USA 0x8019DDF0) and omits commands that would repeat them. The original traps on
a fog record whose near and far values are equal; the source keeps that trap.

Layer records start at +0x18 of the same block with a 0x38-byte stride. Signed
bytes +0x30 and +0x31 count the remaining fade-in and fade-out frames out of 30;
a negative value disables the fade.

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
inside the reserved 0x80700000..0x8077FFFF range, ahead of the two synthetic-DL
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
