# PS5

Status: experimental. Menus, race entry and repeated attract-mode races ran on
one homebrew-enabled console with an earlier diagnostic build. Without its extra
checks, entering a race crashed the title. The cause was a compiler bug that the
build now avoids; see [the race-entry crash](#the-race-entry-crash). The fixed
build has not run on a console yet. Sound, controller input, rumble and saving
are not verified, and no human has visually confirmed the picture, though the
frame pacing logs show steady frame submission.

This is a homebrew title for consoles that can already run homebrew. It draws
with Mesa's RADV Vulkan driver, which is linked into the program because the
console has no Vulkan driver of its own.

## Which firmware works

The port sets no firmware limit of its own. Your console needs a homebrew
enabler that supports its firmware. The driver project also has to work there.
The game has run on one console whose firmware version was not recorded; that
is why the table below still has no row. Only add a row here after someone has
run the console test or the game and reported exactly what happened, including
the firmware version.

| Firmware | Screen | Sound | Controllers | Game |
| --- | --- | --- | --- | --- |
| None confirmed | - | - | - | - |

## Play the game

You need your own USA or Japan Rev A ROM. The title does not contain one.

1. Start your homebrew enabler, with its FTP server and
   [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) or another
   loader that starts titles from `/data/homebrew`.
2. Copy the folder `PPSA91301` to `/data/homebrew/` on the console.
3. Copy your ROM into `/data/homebrew/PPSA91301/`. Use one of these names:
   - `AeroGauge (USA).z64`, `.n64`, or `.v64`; or
   - `AeroGauge (Japan) (Rev A).z64`, `.n64`, or `.v64`.
4. Start **AeroGauge: Recompiled** from the home screen.

If the ROM is missing or is not a supported copy, the console shows a message
and the game closes. If both supported regional copies are present, the USA
copy is preferred.

The touch pad button opens the port's menu. The release includes the HD texture
pack, turned off. To use it, open **Mods** and turn on the `aerogauge-rt64-hd`
pack. An update keeps your choice.

Your saves and settings are in the `data` folder beside the ROM. **To update,
copy the new files over the old ones.** If you delete the folder first, you lose
your saves.

If the game does not start or stops, look at `data/console.log` and the newest
files in `data/logs` and `data/crashes`. Copy them before you start the game
again. Remove anything private before you share them.

## Run the console test

The console test checks the screen, sound, controllers, rumble and the linked
Vulkan driver without the game or a ROM.

1. Start your homebrew enabler and its FTP server, as for the game.
2. Copy the folder `PPSA91302` to `/data/homebrew/` on the console. Replace the
   old one if you have it.
3. Start **AeroGauge Console Test** from the home screen.

| Part | What to expect |
| --- | --- |
| Screen | Four upright bands: red, green, blue and white from the left. A thin yellow line around the edge. A black bar that moves to the right. |
| Sound | A low note from the left for one second, then a higher note from the right, repeated. |
| Controller | A pink square follows the left stick and grows with R2. Cross gives a strong rumble, circle a light one. |

Press OPTIONS to end the test. It also ends after 60 seconds.

The file `/data/homebrew/PPSA91302/console-test.txt` lists every button you
pressed and any step that failed. If there is no such file, the test either did
not start or could not write to its folder. In that case, its messages are in
the console's log.

The console keeps the create and PS buttons for itself. The touch pad button
takes the place of Back/Select, which opens the port's menu in the game.

## Build it

A PS5 build needs an x64 Linux host. Ubuntu 24.04 is the tested continuous
integration host for the equivalent Automobili Lamborghini build path. Install:

~~~bash
sudo apt-get install clang-18 lld-18 llvm-18-dev libclang-18-dev libclang-rt-18-dev \
  libclc-18 llvm-spirv-18 libllvmspirvlib-18-dev glslang-tools spirv-tools \
  libdrm-dev ninja-build pkg-config bison flex rsync wget unzip python3-venv
python3 scripts/build_ps5.py                 # the game
python3 scripts/build_ps5.py --console-test  # the console test
~~~

The game needs `AeroGauge (USA).z64` at the repository root. To include Japanese
support, also place `AeroGauge (Japan) (Rev A).z64`, `.n64`, or `.v64` there, or
set `JAPAN_ROM_FILENAME` to its path. Release builds require both inputs.

To include the HD pack, download `aerogauge-rt64-hd.rtz` from a release into a
folder and add `--hd-textures <folder>`. Unlike the desktop packages, the PS5
release bundles this pack and turns it off by default; the separate HD-text pack
is not bundled.

The results are `dist/PPSA91301/` and `dist/PPSA91302/`. The first run also
builds the SDK, SDL and the Vulkan driver and takes several minutes. Everything
it downloads is pinned and stays in `build-ps5/`. The release workflow zips the
game title folder as `aerogauge-recomp-<version>-ps5.zip`.

The SDK and driver build come from
[PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) and its two sister
repositories. They are GPL-3.0, like this project.

## How it fits together

- Patches 0084 to 0093 hold the dependency changes; see
  [the patch inventory](../patches/README.md).
- CMake cross-compiles the game into static libraries with
  `cmake/ps5/toolchain.cmake` and `cmake/Ps5.cmake`. `scripts/build_ps5.py`
  links them with SDL and the driver, then converts, signs and packages the
  result.
- `ps5/platform.cpp` starts and ends a program the way the console expects, and
  supplies a few functions the console gives no title.
- `ps5/console_test.cpp` uses the game's SDL drivers, Plume layer and Vulkan
  driver, but not RT64 or the game.
- The driver SDK's heap serves `malloc` from direct memory, and patch 0090 puts
  guest memory there too. The console's own heap and anonymous mappings are too
  small.
- The build stops if the program needs a function that no console module
  provides. Such a call would jump to address zero. Mesa declares thousands of
  optional functions as weak imports and tests them for null at run time, so
  the link uses `--no-dynamic-linker` to make the absent ones null. Without it
  the linker lists them as imports, which the console's program format cannot
  express.
- Names supplied with `--defsym` are hidden with a version script, because the
  converter refuses exported symbols. The link also discards the section that
  records space for compiler mod hooks: nothing reads it, and it would land
  where the converter puts the process parameters.
- PS5_Vulkan pins an older payload-SDK revision for building the driver than
  the program links against. The author's own titles use the same pair.
- `exit` and `quick_exit` are intercepted so the title ends the way the console
  expects, and `fork` is replaced because the SDK's always fails and Dear
  ImGui would use it to open a web browser.
- ultramodern redefines `NULL` as a guest pointer, which breaks the console C
  library's mutex initializers, so `cmake/Ps5.cmake` force-includes the two
  affected headers before everything else.
- Every object is built for the same CPU arch: `cmake/ps5/toolchain.cmake`
  sets `-march=nehalem` for the whole cross-compile. The prospero target
  defaults to a newer CPU with AVX, and hlslpp's matrix types change alignment
  with it, so objects built at the two arches disagree about the layout of
  RT64's types. Before this was consistent, the renderer read RT64's device
  pointer 32 bytes away from where RT64 wrote it and the game crashed while it
  started. `scripts/build_ps5.py` stops the build when the compile units
  disagree on the arch flags.
- Mesa needs a newer Meson than Ubuntu 24.04 ships, so the first build creates
  a pinned Python environment in `build-ps5/meson`.

## The race-entry crash

Entering a race crashed the game's main thread at the same frame every time
(vi 940, scene 2 to 5, race_mode 7). See
[issue 224](https://github.com/alondero/aerogauge-recomp/issues/224).
The cause is a code-generation bug in Clang 17 and 18, not a race condition.

- `draw_fade` in `src/aero_race_intro.c` reads the red, green and blue bytes of
  a color from guest memory and combines them. It first runs when a race fades in.
- LLVM's AggressiveInstCombine pass merges the red and green reads into one
  16-bit read. It stores the 64-bit offset of that read in a 32-bit constant.
- Guest address conversion gives the read an offset of 0x80000002. As a signed
  32-bit number, that is negative, so the program reads 4 GiB below the color.
  Nothing is mapped there.
- The pass has this defect in the LLVM 17 and 18 release sources. LLVM 19.1
  keeps the offset at full width.

`CMakeLists.txt` passes `-mllvm -aggressive-instcombine-max-scan-instrs=0` to
the affected Clang versions on every platform. This turns off that one merge.
The `guest_byte_loads` host test fails if the compiler still makes the error.

The crash is not specific to the console. An x64 Linux Release build made with
Clang 18 crashed at the same point in headless mode, and completed race entry
with the option. GCC does not have the defect, so the usual Linux build never
showed it. The guest-memory validation that used to hide the crash did so by
putting a check between the two reads, which stopped the merge.

## What is missing or untested

- Confirmed on one console with the earlier diagnostic build: boot, menus, race
  entry and repeated attract-mode races, with steady frame pacing. Not yet
  verified: the build without that instrumentation, sound, controller input,
  rumble, saving, a human looking at the picture, and any second
  console or specific firmware version.
- Code mods. The console does not allow memory to be made executable in the
  usual way, and code mods need that. The menu explains that they are
  unavailable.
- In-game texture-pack downloads and updates. The release can bundle the HD
  texture pack instead.
- Motion sensors. The PS5 SDL build uses a dummy sensor driver.
- RetroAchievements are not part of this port.
