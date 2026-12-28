# Miyoo Mini

Status: experimental. The game has run on one Miyoo Mini at 30 frames per
second, its full rate. The first build's music crackled; the second build's
deep bass sounded wrong. The cause found for the bass has been fixed, but that
fix and the later move to miyoo64 1.7.0 have not been tried on a device. See
[What has been checked](#what-has-been-checked).

This is a separate build of the stock USA game for the Miyoo Mini family of
handhelds. The device has no GPU, so the build draws with a software renderer.
It leaves out the desktop port's enhancements: no widescreen, high frame rate,
full-course geometry, Easy Turbo, cheats, texture packs, mods, or settings
menus. It is one player only. Japan Rev A is not supported.

## Install

You need your own AeroGauge (USA) cartridge dump. The zip holds no game data.

1. Get the `aerogauge-recomp-<version>-miyoo.zip` package from a
   [release](https://github.com/alondero/aerogauge-recomp/releases) that has
   one, or [build it](#build).
2. Put the Miyoo's SD card in your computer and unzip the package.
3. Copy the folders your system uses to the root of the card and merge them
   with the folders already there. Onion uses `App` and `Roms`. MinUI uses
   `App`, `Emus` and `Roms`. Allium uses `App` and `Apps`. The stock system
   and spruce use `App`.
4. Copy your ROM to `App/AeroGauge/rom.z64`. A `.z64`, `.v64` or `.n64` dump
   works once renamed.
5. Put the card back and start **AeroGauge** from Apps. Onion also lists it
   under Ports.

The first start takes longer because it checks the ROM. Any other version or
a modified ROM is refused. Without `rom.z64`, the game searches the card two
folders deep for a matching dump and keeps a checked copy.

## Controls

| Miyoo | Game |
| --- | --- |
| D-pad | Stick: steer and move through menus |
| A | Accelerate, confirm |
| B | Brake, cancel |
| R1 | Z: drift |
| L1 | L |
| SELECT held + R1 | R |
| X, Y, L2, R2 | C-up, C-down, C-left, C-right |
| START | Pause, advance |
| SELECT held + D-pad | The N64 D-pad |
| MENU | Handheld menu: save states, controls, exit |

The handheld menu's **Controls** page moves buttons. The D-pad gives a full
stick push; there is no analogue steering.

## Saves

Files are in `App/AeroGauge/data`:

- `eeprom.bin` is the cartridge's 4 Kbit save.
- `mempak.mpk` is an emulated Controller Pak in port 1. It is written shortly
  after the game changes it and again on exit.
- `console.log` is the log of the last session. Attach it to a bug report.

A save state does not roll either save file back. Rumble is not available.

## How the build differs from the desktop port

| Part | Desktop | Miyoo |
| --- | --- | --- |
| Recompiler inputs | `aerogauge.us.toml` with native replacements | `scripts/gen_miyoo_recomp.py`: the same function map and stubs, two hooks |
| Runtime | N64ModernRuntime | `miyoo/hh`, vendored from miyoo64 |
| Renderer | RT64 on a GPU | Software renderer in `miyoo/hh/gfx` |
| Audio microcode | Generated `src/aspMain.cpp` | C version of the same microcode in `miyoo/hh/audio` |
| Functions replaced by port code | Yes | ROM bodies recompiled, except the Controller Pak access routines and four number conversions |

The hooks are the scheduler audio-backlog recovery and the sound players' lost
frame event, both described in the
[audio reference](reference/audio.md#scheduler-audio-backlog). Threads here
are cooperative too, so late retraces can arrive in a burst.

`miyoo/hh/hh_aero.c` holds the game-specific parts: the Controller Pak image,
its three access routines, and those hooks. `miyoo/hh/hh_recomp.c` connects the
recompiled code's libultra calls to the runtime. The reported audio length is
capped at one retrace, for the reason given under
[host queue backpressure](reference/audio.md#host-queue-backpressure).

A slow frame is drawn in slices so the sound does not stop. While a frame is
drawn, only the thread that starts RSP tasks and the thread that queues sound
run. The runtime recognises them by those calls, not by fixed thread numbers.

The game's scheduler asks for the frame to be set aside (`osSpTaskYield`) when a
sound task is due and a frame is still being drawn. The runtime does so, runs the
sound task, and then continues the frame. Without this, any frame that took
longer than one retrace (16.7 ms) delayed the sound task until the game had
rebuilt its command list. Blocks of sound were then joined out of step, which
added a rumble below 60 Hz.

From miyoo64 1.7.0, common kinds of triangle and 2D row have a function of their
own, which draws four or eight pixels at a time. They are ARM code, so the PC
build does not use them.

The game asks for a finished picture at the next retrace, so it is held until then
and given a refresh of the screen of its own, which keeps the steps between
pictures even. The game's clock follows the screen's, and the sound is resampled to
match. When drawing takes over two retraces, the game begins the next picture at
once; the finished one then gets the next retrace's refresh, as it would on an N64.

The runtime comes from [miyoo64](https://github.com/mr-finster/miyoo64) (MIT,
release 1.7.0, commit `459dc642`, its Dr. Mario 64 port) through the
[Automobili Lamborghini port](https://github.com/alondero/automobililamborghini-recomp).
Its licence is `miyoo/LICENSE.miyoo64`. Changes made here are under this
repository's licence. The zip carries both, and N64Recomp's, in
`App/AeroGauge/licenses`. miyoo64 1.7.0's shortcut for held notes is left out: this
port's volume ramp already follows the game's own microcode exactly.

## Build

The build needs Linux or WSL, Python 3.11 or later with numpy, CMake, a host
compiler, and the Miyoo Mini cross toolchain
([shauninman/miyoomini-toolchain-buildroot](https://github.com/shauninman/miyoomini-toolchain-buildroot),
release v0.0.3) unpacked at `/opt/miyoomini-toolchain`. Set `MIYOO_TOOLCHAIN`
for another location.

~~~sh
miyoo/tools/setup.sh <build dir> <rom>
miyoo/tools/build_miyoo.sh <build dir> <output zip>
~~~

`setup.sh` builds N64Recomp at the commit in `miyoo/N64RECOMP_COMMIT`, checks
the ROM, and writes the recompiled C into the build directory. That C is made
from the ROM. Keep the build directory outside the repository.

`build_miyoo.sh` cross-compiles, then refuses to make the zip unless the
shipped files contain no ROM data (`miyoo/tools/leak_scan.py`), no host paths,
and only the listed files. The leak scan can take a few minutes.

A 32-bit PC build of the same sources runs without a device or a window. It
needs `gcc-multilib`:

~~~sh
cd <build dir>
make -f <repo>/miyoo/hh/Makefile.handheld GEN=gen PLAT=pc
AERO_ROM=rom.z64 AERO_NOPACE=1 AERO_EXIT_AT=1800 AERO_DUMP=frames \
  build/hh-pc/aerogauge
~~~

Create the `frames` directory first. The log goes to
`aero_save/console.log` in the current directory.

The ARM build runs on a PC under `qemu-arm` (package `qemu-user`):

~~~sh
miyoo/tools/smoke_arm.sh <build dir>
~~~

It needs both builds. It plays from boot into a race with the fast rows, without
them, and without the second drawing thread. It fails unless every run, and the
PC build, print the same hashes of N64 memory and of the picture. Then it plays the
same script at the game's own speed on a simulated screen, with drawing made to take
at least 28 and then 36 ms, and fails if pictures have no refresh to wait for.

The `build-miyoo` job in the release workflow runs the host tests, the ROM
build, a short PC run, the packaging gates and `smoke_arm.sh`. It removes the ROM
and the generated code before it uploads the zip. A release is not published if
this job fails.

### Runtime knobs

On the device, put knobs in `App/AeroGauge/data/debug.cfg` as `name=value`
lines. A lowercase name sets `AERO_<NAME>`. On the PC build, set them in the
environment. These belong to the handheld build only; the desktop port's
settings are in [Configuration](configuration.md).

| Knob | Purpose |
| --- | --- |
| `AERO_ROM` | Path to the ROM file |
| `AERO_SAVE_DIR` | Directory for the save files |
| `AERO_NOPACE=1` | Run as fast as the host allows |
| `AERO_EXIT_AT=<vi>` | Stop after that many video interrupts |
| `AERO_PADSCRIPT=<spec>` | Press buttons at given interrupt counts, for example `560:s,570:` |
| `AERO_DUMP=<dir>` | Write every 60th frame as a PPM image |
| `AERO_DUMP_EVERY=<n>`, `AERO_DUMP_FROM=<n>` | Choose which frames are written |
| `AERO_INTRES=<pct>` | Render 3D at a percentage of native resolution |
| `AERO_AUDIO=0` | Disable audio output |
| `AERO_AUDIOFREE=0` | Leave the sound card thread on the game's CPU core |
| `AERO_SPYIELD=0` | Make sound tasks wait for the frame being drawn |
| `AERO_GFXDELAY=<ms>` | Make every frame take at least this long to draw |
| `AERO_PRIO=0` | Run the game at normal priority |
| `AERO_THREADS=1` | Draw on one core |
| `AERO_PANEL=0` | Show each picture as soon as it is drawn |
| `AERO_LOADPIC=0` | Show the boot frames before a resumed save state |
| `AERO_QROW=0`, `AERO_QROW8=0`, `AERO_ROWFAST=0`, `AERO_ROWNP2=0`, `AERO_ROWQ=0`, `AERO_ROWE=0`, `AERO_ROWZ=0`, `AERO_ROW2D=0`, `AERO_QUADSPAN=0`, `AERO_WHITESPAN=0`, `AERO_CMBNOZ=0`, `AERO_BLENDBIL=0`, `AERO_2DBILNEON=0` | Turn off one kind of fast row or span (A/B test) |
| `AERO_MIPLOD=<0-3>` | How distant textures pick a smaller copy. `2` (default) smooths every one; `1` smooths only those the game asks for |
| `AERO_ACMPBLEND=0` | Ignore the game's own alpha-compare threshold (A/B test) |
| `AERO_BLEND2=0` | Blend once where the game asks for two blends (A/B test) |
| `AERO_2DFADE=0` | Turn off miyoo64 1.7.0's handling of faded 2D pictures (A/B test) |
| `AERO_STATEHASH=<n>` | Print a hash of N64 memory and the picture every n frames |
| `AERO_WATCH=<hex address>` | Log changes to one word of N64 memory |
| `AERO_LOGVERBOSE=1` | Log frame and task counts every second |

### Reading the log for speed and sound

`console.log` has one `PERF` line for every 300 frames. `fps 30.0` is full
speed: the game draws 30 frames per second. `aud dry` counts the times the
sound buffer ran empty. `cb max` is the longest time in milliseconds between
two turns of the sound card thread, and `late` counts turns over 20 ms. The
one device log so far shows about 30 and 200 to 270 in every line, with no
dropouts reported. `yield` counts the times drawing was interrupted: near 300
means that most frames took longer than one retrace. The `SHOWN` line counts how many
screen refreshes each picture stayed up; at full speed nearly all are under `2`.
`paced` counts the pictures shown at their own retrace's refresh and `a refresh later`
those that took the next one, because the game had already begun another picture.
`at once` counts those with no refresh to wait for, and should stay near 0.

## What has been checked

Checked on 2026-12-21 and 2026-12-22 with the USA ROM:

- PC build: boot, logos, title, machine select, the start of a Grand Prix
  qualifying race, steering, collisions, the HUD and the pause menu, using
  scripted input and dumped frames. The attract loop ran for 30,000 video
  interrupts without a crash, including races on two courses.
- Audio: a capture of the PC build has sound from the logos to the race. Its
  levels were measured; nobody has listened to it.
- ARM build under `qemu-arm`: the same script up to the start of the race.
  The sampled frames show the same scenes as the PC build. The pages of the
  handheld menu were drawn to image files.
- Audio mixer: compared with the RSPRecomp translation of the game's own audio
  microcode on every audio task of a 4,000-interrupt scripted run. All output
  samples were equal.
- Sound under slow drawing: PC build runs of 2,000 interrupts with frames held
  to 0, 15, 20, 28 and 40 ms. The level below 60 Hz stayed within 1 dB. With
  `AERO_SPYIELD=0` it rose by 14 dB below 30 Hz at 18 and 20 ms.
- The attract loop's sound against a Mupen64Plus capture: equal loudness, and
  long stretches equal to within a few units. About 27% of blocks differ, at
  individual notes; the reason was not established.
- The game created its EEPROM save, and a second start loaded it.
- `build_miyoo.sh` passed its gates on the real build.

Reported on 2026-12-22 from a Miyoo Mini (model 283, 1500 MHz), before the
sound changes: the attract race and the start of a player race held 30.0
frames per second, with about 20 ms of drawing in each 33 ms frame. The music
crackled, although the log showed no empty sound buffer. With the mixer and
sound thread changes, the crackling was gone but the deep bass sounded wrong.

Checked without a ROM, by the tests listed in
[Testing](testing.md#miyoo-mini-checks): the generated recompiler inputs, the
renderer helpers, and the runtime around a stand-in game.

Checked on 2026-12-27, for the move to miyoo64 1.7.0, with the USA ROM in the
release workflow:

- PC build against the build before the move: the same button script from boot
  into a Canyon Rush qualifying race, 697 frames compared one by one. Each frame
  is shown one refresh later. At most 983 of its 76,800 pixels differ clearly; in
  the frames looked at, they are the outline of an overhead banner, now cut at
  the alpha threshold the game asks for. With `AERO_ACMPBLEND=0`, all 140 frames
  sampled were identical.
- ARM build under `qemu-arm`: the runs of `smoke_arm.sh` agreed with each other
  and with the PC build.

- Picture pacing, with the stand-in game of `tests/test_miyoo_runtime.py` under
  `qemu-arm` on a simulated 59.77 Hz screen: with drawing made to take 20, 28 and
  36 ms (`AERO_GFXDELAY`), every picture waited for its refresh and nearly all stayed
  up for two, two and three refreshes. With the real game in a race, at least 28 ms
  a picture, about 260 of 300 stayed up for two refreshes and none were `at once`.
- Overload: two copies of the game on the same two cores stopped for good near the
  race, in the game's sound code. With the
  [lost frame event](reference/audio.md#a-sound-players-lost-frame-event) given back,
  all four copies tried played on to the end.

The 1.7.0 runtime has not been run on a device, so its speed, picture pacing
and sound there are unknown.

Not checked: the current sound output on a device; a finished race; saving and
reloading records or Controller Pak ghosts from the game; save states; the other
courses. The picture was not compared with an N64 or another emulator.

## Known limits

- One player. Ports 2 to 4 report no controller.
- No Rumble Pak. Port 1 always holds a Controller Pak.
- No analogue steering.
