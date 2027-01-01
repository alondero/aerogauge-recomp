# AeroGauge: Recompiled

![AeroGauge: Recompiled fan art by Gary (POOTERMAN)](docs/aerogauge-fan-art.png)

AeroGauge: Recompiled is a PC version of the Nintendo 64 racing game AeroGauge.
It runs your own copy of the game in a native window.

This version includes an in-game settings screen. Some visual enhancements and
less common hardware paths still need more testing; see Known limitations.
The details below describe this checkout. A release archive can predate it, so
check the release notes before expecting newly merged features.

## Feature and status summary

- Status: **Beta / mostly playable**. The main game runs, while visual
  enhancements and less common hardware paths still need more testing.
- Platforms: Windows x64, Linux x64 and ARM64, Android ARM64, and
  experimental PS5 homebrew.
- Multiplayer: local split-screen multiplayer. Online play is not supported.
- Rendering: widescreen and high-resolution rendering, adjustable draw
  distance, and experimental full-course geometry.
- Frame rate: original 30 Hz game logic, with RT64 presentation-rate and
  interpolation options. Craft physics can optionally run at 60 or 120 Hz.
  This is not a full 60 FPS game-logic conversion.
- Experience presets: **Authentic 1997** plays like the original, and
  **Modern 2026** adds a speed-sensitive camera, bloom, haze, 60 Hz physics and
  quicker race starts. Everything can also be set separately.
- Texture packs, [music packs](docs/music-packs.md) and mods: experimental.
- Steam Deck: expected to use the Linux x64 Vulkan build; device-specific
  validation is still incomplete.
- Development is AI-assisted, with source review and regression tests in the
  normal contribution workflow.

## Required ROM

You must provide your own legally dumped, unmodified 8 MiB AeroGauge ROM. The
port accepts the three common N64 byte orders (`.z64`, `.n64`, and `.v64`) and
normalizes them before validation. Do not use a file with extra copier/header
bytes; the exact size is 8,388,608 bytes.

SHA-256 and CRC32 below are for the canonical big-endian `.z64` bytes. Byte-
swapped copies contain the same game after normalization but naturally have
different raw-file hashes.

| Copy | Cartridge serial | Size (bytes) | SHA-256 | CRC32 |
| --- | --- | ---: | --- | --- |
| AeroGauge (USA) | NAGE | 8,388,608 | `2cc529109b11b00289d87f693a40591ef260d1dc7c1129113966ba6ddb1be4a5` | `198b9e0e` |
| AeroGauge (Japan) (Rev 1), called Japan Rev A here | NAGJ | 8,388,608 | `1abff752862450bbfd3cfbb75b1c217daa57f524bee65f14ae436519a615368a` | `f322b641` |

Additional raw-file CRC32 values used for launcher verification: USA `.v64`
`04038cb8`, USA `.n64` `1b3db347`, and Japan Rev A `.v64` `1a5f6c19`. Other
revisions, including the original Japanese release and the European release,
are not supported.

## Supported computers

Release targets are:

- Windows 10 or later, 64-bit, with Direct3D 12 support.
- Linux, x64 or ARM64 (aarch64), with Vulkan support. Choose the archive
  matching your architecture. ARM64 binaries are built on Ubuntu 24.04;
  `linux-build-info.txt` in the archive records the measured glibc symbol
  requirement. See [BUILDING.md](BUILDING.md) for dependencies and source
  builds on older distributions.
- Android 9 or later, ARM64, with a compatible Vulkan driver. See
  [Android setup](docs/android.md) for touch controls, ROM import, and GPU drivers.
- Miyoo Mini handhelds, experimental and tried on one device so far. This is
  a separate build of the stock USA game. See [Miyoo Mini](docs/miyoo.md).
- PS5 homebrew, experimental and tested on one console. See [PS5](docs/ps5.md).

macOS is not a supported target in this branch. A build that compiles on
another system is not proof that the game runs there.

## Run a release

On Android, install the APK and use **Import ROM** in the app, then **Play
AeroGauge**. See [Android setup](docs/android.md). For the PS5 homebrew title,
follow [PS5](docs/ps5.md). Desktop instructions:

1. Download the archive for your system from
   [GitHub Releases](https://github.com/alondero/aerogauge-recomp/releases).
2. Extract it to a folder.
3. On Windows, start `aerogauge_modern.exe`. On Linux, start
   `./aerogauge_modern`. On first launch, choose your legally dumped USA or
   Japanese Rev A ROM in the file picker. Supported byte orders are `.z64`,
   `.n64`, and `.v64`; the filename does not matter in the picker. You can
   instead pass the ROM with `--rom` or `--game` as described below.
4. To add AeroGauge to the Linux applications menu with
   its icon (including native Wayland taskbars), run
   `./install_linux_launcher.sh` once and start it from the menu. If you move
   the extracted folder, run the installer again to refresh the launcher.

The archive contains the program and its support files. It does not contain the
game ROM. A validated ROM copy is kept in the application data directory and
reused on later launches. You can also place `AeroGauge (USA).z64` or
`AeroGauge (Japan) (Rev A).z64` beside the program (either `.n64` or `.v64`
also works). The program checks those names in the working directory, then
beside the executable, before cached copies, preferring USA within each
directory. Passing a ROM path as the program's first argument also remains
supported. An invalid explicit path reports an error without choosing another
ROM. Japanese Rev A retains its original title, vehicle/course/difficulty
names, announcer, and game behavior. Each region has separate game saves.
Other revisions, including the original Japanese release, are not supported.

## Launcher and command-line integration

Desktop release archives include `recomplauncher.json`, the manifest used by
RecompLauncher and compatible launchers for Easy Setup, verified-copy checks,
settings, save backup, and launch arguments.

Executable names are `aerogauge_modern.exe` on Windows and
`./aerogauge_modern` on Linux. The command-line contract is:

```text
aerogauge_modern --rom <path-to-rom> --data <path-to-data>
aerogauge_modern --game <path-to-rom> --data <path-to-data>
```

`--rom` and `--game` are equivalent. Either form accepts `--option=value` or
`--option value`. An explicit ROM is authoritative: the first-run picker is
skipped, and an unreadable, wrong-sized, wrong-region, or otherwise invalid
file exits non-zero with a one-line error. `--data` selects one directory for
settings, saves, logs, crash reports, caches, and the validated imported ROM
copy. `RECOMPLAUNCHER_DATA` supplies the same directory when `--data` is not
present; `--data` wins if both are set.

`--no-update-check` is accepted for launcher compatibility. This port does not
currently have a self-updater, so the flag is a no-op.

Portable mode is enabled by creating an empty file named `portable.txt` beside
the executable. The file only needs to exist. In portable mode, user data moves
to `recompdata` beside the executable rather than the operating-system user
directory. `--data` or `RECOMPLAUNCHER_DATA` takes precedence over the marker.
Release archives do not contain `recompdata` or populated settings files; both
are created when needed.

## Build from source

Building from source is a developer task and requires a matching ROM. See
[BUILDING.md](BUILDING.md) for the tools and complete commands.

## Controls

These are the default port bindings:

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Confirm / accelerate | X | A |
| Cancel / brake | C | B |
| Steer | Arrow keys or W/A/S/D | Left stick |
| Drift | Z | Left trigger |
| Pause / advance | Enter | Start |
| L button | Q | Left shoulder |
| R button | E or R | Right shoulder or right trigger |
| C buttons | I/J/K/L | X/Y/right stick |
| Look behind (hold) | V | Press left stick |
| Quick restart | Ctrl+R | Not bound |

The port exposes one physical controller as Controller 1.

## Settings

The desktop app starts AeroGauge directly. Set `AERO_LAUNCHER=1` to open the
launcher first and choose **Start Game**, **Settings**, or **Mods**. During play,
open Settings with **Escape**, **F10**, or controller **Back**. This also works
in fullscreen. Use the mouse, keyboard, or controller D-pad; the screen shows
the active button prompts. See [Configuration](docs/configuration.md) for what
`AERO_LAUNCHER` reaches.

Settings are grouped into seven pages: Graphics, Camera, Gameplay, Audio,
Controls, Rumble & Motion, and Mods. Highlight any option to read what it does.

**Graphics** starts with the **Experience preset**, which sets up the whole game
in one step: [Authentic 1997 or Modern 2026](docs/configuration.md#experience-presets).
The everyday choices follow: window mode, aspect ratio, frame
rate, **Graphics quality**, and **Track visibility**. Press **Apply** to keep
changes or **Discard** to cancel them.

- **Graphics quality** is the quickest way to tune the picture. Low suits weaker
  hardware, Standard is the default, and High adds smoother edges and full detail
  on distant craft. It reads Custom when your settings match none of them.
- **Track visibility** sets how far ahead you can see the circuit. Original
  matches the Nintendo 64, Extended sees further, and Whole circuit draws all of
  it. Whole circuit is experimental and can cost performance or show visual
  errors.
- **Show advanced settings** reveals resolution, supersampling, anti-aliasing,
  colour precision, distant craft detail, HUD position, and troubleshooting
  options. You do not need these to play.

**Gameplay** has a separate **Easy Turbo** switch for each player. It is off by
default. With it on, press the R button during a race to start Turbo and use the
assisted Boost Start. **Simulation rate** runs craft physics and collisions at
60 or 120 Hz instead of the original 30 Hz. Races feel slightly different, and
Time Trial, replays, and demos stay at 30 Hz. The same page has two cheats for Player 1: **No damage**
and **Always in first place**. Cheats are experimental and turn off when you
quit; see [Cheats](docs/cheats.md) for behavior and limits. Gameplay changes
apply immediately.

The **Audio** page controls the game's master volume and a mute switch. Both
are saved as soon as they are changed and apply immediately. They change the
game's output only: your system mixer volume and the game's own music and
effects balance are untouched.

For two players, open **Controls > Assign players**. Press a button on each
gamepad in player order, or assign the keyboard to one player, then confirm.
Use each player's **Edit Profile** to configure driving and menu bindings.
Choose the game's **2 Players** mode to race in split screen. Assign devices
again after restarting or reconnecting a controller; saved bindings and profile
choices are retained. Before assignment, keyboard and gamepads share Player 1.
See [Controllers](docs/controllers.md) for device and assist behavior.
F11 and Alt+Enter switch fullscreen. Graphics API and texture-dump changes take
effect after a restart.

The **Mods** page installs and manages AeroGauge packages. Install packages
before starting the game; scanning and installation are disabled while it is
running. Code mods load at game start and require a restart after changing
them. RT64 texture packs can be enabled, disabled, and reordered while playing.
To install a texture pack, set `AERO_LAUNCHER=1`, open **Mods** in the launcher,
and use **Install Mods** to select its `.rtz` archive. You can also copy the
archive into your user-data `mods/` folder before launching. Manage texture
packs in Mods; Graphics has no separate texture-pack path control.
On Windows and Linux with the USA ROM, **Mods** can also download and update the
[HD texture packs](docs/modding.md#companion-texture-packs) from this project's
GitHub releases.
Mod support is experimental; see [Modding](docs/modding.md) for package
requirements and limits.

## Saves and files

The program stores its files in one application data directory. When `--data`
or `RECOMPLAUNCHER_DATA` is set, that directory is used for normal player and
launcher-managed data. Otherwise the defaults are:

- Windows: `%LOCALAPPDATA%\AeroGaugeRecomp\`
- Linux: `$XDG_CONFIG_HOME/AeroGaugeRecomp`, or
  `~/.config/AeroGaugeRecomp`
- Android: app-private `files/AeroGaugeRecomp`
- Portable mode: `recompdata` beside the executable, when `portable.txt`
  exists beside the executable

The contents of `portable.txt` do not matter. Its presence beside the
executable selects portable mode unless a data override is set.

`graphics.json` stores display settings, including draw distance and
full-course geometry. `enhancements.json` stores the Easy Turbo + Boost
Start assist setting, the simulation rate, the per-player rumble and motion preferences, and the
master volume and mute. Game saves are in the `saves` subfolder. Back up
that folder before testing a new build.

The Windows release opens no console window. Each run writes a log file to
the `logs` subfolder, and a crash report to the `crashes` subfolder. Attach
the log file when you report a problem; see
[Debugging](docs/debugging.md#logs) for the details.

## Known limitations

- Supported ROMs are USA and Japan Rev A. Local USA-only builds remain possible.
- Full-course geometry is experimental.
- Texture dumping remains a developer feature.
- Mod support is experimental, and packages must target AeroGauge Recompiled.
- Platform, graphics-driver, and physical-controller coverage is incomplete.
  See [graphics acceptance](docs/graphics-acceptance.md) for measured coverage.
- The settings screen is not shown by headless test runs.

See the [documentation map](docs/README.md) for developer documentation, test
commands, and configuration details.

## Special thanks

Thanks to [Gary (POOTERMAN)](https://www.deviantart.com/pooterman) for creating
and sharing the fan art featured at the top of this README and used for the
Windows, Linux, and Android application icons.

## License

Project code is licensed under [LICENSE](LICENSE). The game and dependency
submodules have their own licenses. You must provide your own ROM.
