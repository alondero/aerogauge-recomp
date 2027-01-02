# Settings frontend

## Status

The shared RecompFrontend settings screen is part of the Windows, Linux, and
Android game paths. Android presents it from the in-game menu and omits the
desktop-only window, API, and developer-tool controls. It still needs a
graphics device.

The desktop app starts the game directly by default. Set `AERO_LAUNCHER=1` to
open the launcher with Start Game, Settings, and Mods options before gameplay.
Package installation needs that pre-game launcher, because the Mods manager
disables its scan and install operations during gameplay: its refresh closes
package handles used by the running game. The Mods tab stays available from
Settings while playing, for listing packages, toggling runtime-toggleable
content, and disabling a package that failed to load.

Headless test runs do not show the menu.

## Player behavior

Open the menu with **Escape**, **F10**, or controller **Back**. It can open while
the game is fullscreen. Use the mouse, keyboard, controller D-pad, or touch. The
page shows the active button prompts.

While the menu has focus, RecompFrontend disables gameplay mappings and the
port queues the raw SDL events for the frontend. The race keeps running unless
**Pause while settings are open** is on, which freezes the game thread's race
update and quiets the race sounds as the game's own pause does. Music,
presentation and the menu keep running.
Hotplug events continue to be handled. Closing the menu returns input to the
game.

The shared frontend has these pages:

| Page | Options | Save behavior |
| --- | --- | --- |
| Graphics | Experience preset, Display (window, aspect ratio, frame rate), Graphics quality, Track visibility, Effects (post-processing, haze, craft lighting, trails and sparks), and Performance (dynamic resolution and the performance overlay). Show advanced settings reveals resolution, supersampling, anti-aliasing, colour precision, distant craft detail, HUD position, texture and picture filtering, and troubleshooting options | Apply saves the edited graphics fields. Discard restores the page snapshot. Graphics API, anisotropic filtering, the developer overlay, and the texture dump folder take effect after restart. |
| Camera & HUD | Field of view, chase distance and height, speed effect, shake, and lean; race display style, speed unit, size, opacity and split times | Immediate; the port saves them in `enhancements.json`. |
| Gameplay | Easy Turbo for each player, simulation rate, race options, analog triggers, auto-accelerate, flight coach, and the Player 1 cheats | Immediate. The port saves these in `enhancements.json`; cheats are session-only. See [Cheats](cheats.md). |
| Audio | Volume, Mute, Soundtrack, and separate Music, Engines, Effects and Announcer volumes | Immediate; the port saves them in `enhancements.json`. The volume slider is disabled while muted. |
| Controls | Assign up to two players and edit each player's keyboard or controller profile for driving and menu actions | The frontend saves bindings to `controls.json` when the page closes. |
| Rumble & Motion | Rumble strength and tilt steering for each player. Show advanced settings reveals collision and Turbo rumble strength and the tilt dead zone | Immediate; the port saves them in `enhancements.json`. |
| Mods | Install and manage AeroGauge code packages and RT64 texture packs | The runtime stores package enablement and order in `mods.json`; code mods load at game start, while texture packs can be toggled and reordered during play. |

F11 and Alt+Enter still switch fullscreen. The shared General page is hidden
because this port does not implement all of its audio, mouse, and gyro services.
The Controls page provides Assign players and a separate profile editor for
each player. See [Controllers](controllers.md) for setup and disconnection behavior.

### Race display

**Style** on the Camera & HUD page picks the race display:

- **Classic** is the game's own display, drawn by the recovered panel code. This
  path is unchanged.
- **Modern** is drawn by the frontend at the window's full resolution: place,
  lap and race clock, split times, hull damage with a green pulse while it
  repairs, a speed dial with Turbo and heat gauges, height while airborne, the
  circuit map and a wrong-way banner. Split screen gives each player a panel and
  shares one map.
- **Minimal** keeps the numbers, the damage bar, the speed arc and the heat ring,
  without panels or the map.
- **Off** removes the gauges.

Countdown, announcements, pause and results are always the game's own.

`src/aero_hud_capture.c` reads the race state where the original panels are
drawn. `src/aero_hud_telemetry.cpp` adds splits and shares a complete frame with
the renderer's present thread through a double buffer. `src/ui/aero_modern_hud.cpp`
shows the document while frames keep arriving and hides it when the game pauses,
leaves the race or the settings open. It never takes input.

The layout is `assets/frontend/hud/hud_modern.rml` and `.rcss`. Plates, gauges
and the map are vector shapes drawn by the `hud-canvas` element in
`src/ui/aero_hud_canvas.cpp`, so they stay sharp at any resolution. Sizes are in
`em`, so one font size scales everything. Display size is limited on narrow
windows so that the panels never meet.

The look comes from the original: the sheared teal plates, amber digits and
worn stencil lettering of the 1997 panels, with hazard stripes, barcodes, bolts
and grime added. Keep new elements in that style. Avoid clean rounded cards.

### Performance overlay and dynamic resolution

**F3** steps the performance overlay through Off, Minimal, Detailed and Graph.
Minimal shows the presented frame rate. Detailed adds the 50th, 95th and 99th
percentile frame times, the 3D render and GPU times, the game's refresh rate,
the 3D resolution and scale, the textures and shaders still loading, and audio
gaps. Graph adds the last 240 frame times. It can sit in any corner.

**Dynamic resolution** lowers the resolution of the 3D picture when frames take
longer than the target allows and raises it again when there is room. Only the
3D picture changes; the Modern race display, the overlay and menus stay sharp.
The Classic race display is part of the 3D picture, so it softens with it.

### Craft lighting and effects

**Craft lighting** changes only the light the game has already chosen for each
craft. Standard adds a coloured edge for the circuit, a stronger tint from
coloured tunnels, an amber or cyan glow from Turbo and a flash on impact.
Reflective also draws a reflection over each craft's bodywork and canopy. The
reflection is strongest at edges and along a horizon line, so paint and decals
that face the camera stay clear. Off is the original lighting.

**Trails and sparks** adds to the game's own flames, sparks and spray: exhaust
ribbons that turn from amber on the ground to cyan in the air and burn brighter
with Turbo, wingtip trails in fast banked turns, sparks that fall and bounce,
and spray over water. High uses longer ribbons and twice the sparks of Enhanced.
Original adds nothing. Both options need the RT64 renderer.

### Layout rules

Each page shows everyday options first and keeps the rest out of the way:

- Specialist options sit behind **Show advanced settings**. The switch only
  changes what is visible. It is never saved and never asks for Apply.
- An option that cannot do anything is hidden: window size in fullscreen, the
  custom frame rate unless Frame rate is Custom, supersampling at Match window,
  and the tilt options while tilt steering is off.
- One option covers one idea. Graphics quality and Track visibility each stand
  for several stored fields and read **Custom** when the fields match no choice.
  They write those fields only when the player changes them, so hand-edited
  values survive. [Configuration](configuration.md#graphics-quality) lists the
  exact values.
- Graphics quality is derived. While edits are staged only its staged value
  follows them. The committed value changes when the page loads saved settings
  or the player presses Apply, so Discard restores it like any other option.

- Experience preset is derived in the same way and covers the Camera and Gameplay
  pages too. Choosing one stages its Graphics fields; Apply saves the whole
  preset, including edits made on the page after choosing it, and Discard drops
  it. [Configuration](configuration.md#experience-presets) lists the values.
- Bloom, Speed blur, Tone mapping and Vignette appear only when Post-processing
  is Custom.

The options in `src/ui/aero_setting_controls.cpp` are listed in one table, and
`src/aero_settings.cpp` holds each one's key, environment variable, range,
default and preset values. Add a setting to both.

Section headings come from `recompui::config::add_section`, added by patch
[0072](../patches/README.md). The port creates the Graphics page itself in
src/ui/aero_frontend_settings.cpp instead of using the shared graphics tab.

Whole circuit is experimental. It can cost performance or show visual errors.
Easy Turbo changes the driving controls and is off by default.
Mod loading is experimental. If an enabled package fails at startup, the
settings overlay opens on Mods with the runtime error so the package can be
disabled before starting AeroGauge again. A failed package does not retry by
itself and does not cause a boot loop.

## Touch input

Status: **Experimental**. The menus accept touch on Android and on any SDL
platform that reports touch, such as a desktop touch screen.

SDL turns the first finger into mouse events, so a tap selects as a click does.
Patch 0068 adds what a mouse does not need:

- A vertical drag of 20 density-independent pixels or more scrolls the nearest
  vertically scrollable list under the finger. Mostly horizontal motion does not.
- Once a drag scrolls, releasing it does not click the row it started on.
- A release at 0.3 density-independent pixels per millisecond or faster, within
  60 ms of the last motion, keeps the list moving with RmlUi's smooth scroll.
- Dragging past either end holds the list there and re-anchors, so reversing
  scrolls back at once.
- A press on a draggable element, such as a slider handle or a scrollbar bar,
  keeps RmlUi's own drag.
- Lifting the finger clears hover, so no row stays highlighted as if a cursor
  rested on it. Focus is unchanged.

Only mouse events SDL marks with `SDL_TOUCH_MOUSEID` can start, move or release
a gesture. Two parts of the path see other events: `SDL_FINGERUP` clears hover
when no touch press is held, and while the menu does not capture the mouse,
every event ends any gesture in progress. Mouse, keyboard and controller input
otherwise reach RmlUi unchanged.

Patch 0071 adds the on-screen keyboard. A focused text field asks for it and
losing focus hides it, where SDL reports a screen keyboard; desktop text input
is unchanged.

### Threads

The gesture runs in the frontend's event loop, in RT64's draw hook on the
present thread, under the same lock as the rest of the menu. It changes only
RmlUi state and makes no SDL call.

RmlUi asks for the on-screen keyboard from that same loop. Patch 0071 keeps SDL
off that thread: RmlUi's request is recorded in a small queue with its own lock,
and `aero::menu::update()` applies the latest request on the SDL main thread
through `recompui::apply_screen_keyboard_request`, beside `SDL_PollEvent`. Only
that call uses `SDL_HasScreenKeyboardSupport`, `SDL_SetTextInputRect`,
`SDL_IsScreenKeyboardShown`, `SDL_StartTextInput` and `SDL_StopTextInput`. The
queue's lock is never held while another lock is taken. A show and a hide that
arrive before the main thread runs collapse into the hide.

### Android

On Android the touch pad is a separate view above the game. While the menu
owns input, `TouchControls` hides the whole pad, Menu included, and releases
any held input, so every touch reaches the menu. It reads the same published
capture state as the guest input gate (`aero::menu::captures_input()`) through
`GameActivity.nativeMenuOpen()` on each 100 ms redraw. This hand-over predates
these patches and is not tested by them.

### Verification

`frontend_touch_scroll` sends real `SDL_Event` values through the same
dispatch function `ui_state.cpp` calls, against a headless RmlUi layout.
`frontend_screen_keyboard` focuses a real RmlUi text field through the
production system-interface wrapper and checks the SDL calls the main thread
would make. See [Testing](testing.md#ctest). The Build contracts workflow
builds both tests, compiles the patched `ui_state.cpp` and `src/aero_menu.cpp`,
and runs the frontend tests on every change to these files.

Not covered by an executed test: the two calls inside `ui_state.cpp` (the
dispatch call in the event loop and the gesture reset at shutdown), and the
call from `aero::menu::update()`. They are compiled in CI. No Android device,
desktop touch screen or rendered menu was touched for this change. The gesture
and the on-screen keyboard on a device are **Unverified**.

## Environment overrides

These variables are read-only launch overrides. The matching menu option is
disabled when one is present, and its help text names the variable:

- AERO_TEXTURE_DUMP
- AERO_FULL_TRACK
- AERO_FORCE_FULL_LOD
- AERO_EASY_TURBO
- AERO_EASY_TURBO_P2
- AERO_SIM_RATE
- AERO_DRAW_DISTANCE_SCALE
- AERO_MASTER_VOLUME
- AERO_MUSIC_PACK
- AERO_EXPERIENCE_PRESET, which disables every option the preset covers
- the variable of each camera, gameplay, audio, effects and filtering option;
  [Configuration](configuration.md#player-and-normal-launch-settings) lists them

The override wins for that run. The menu must not copy an overridden value into
the user's JSON file.

`AERO_TEXTURE_PACK` is a legacy override with priority over Mods packs. It has
no Graphics control. [Modding](modding.md#legacy-texture-pack-setting) explains
how to clear it and manage packs in Mods.

AERO_FULL_TRACK and AERO_DRAW_DISTANCE_SCALE both lock Track visibility.

AERO_RUMBLE=0 disables the rumble controls for both players;
AERO_RUMBLE_TURBO=0 disables only Turbo rumble. Other values leave the saved
strengths active. Neither gate changes stored preferences.

AERO_MASTER_VOLUME pins the Audio page's level for the run and disables its
slider. The mute switch stays available, because muting is independent of the
saved level. The override does not change the stored value.

## Ownership and threads

The frontend owns temporary page values and confirmation state. The port owns
the JSON files and the live settings snapshot. aero_menu::update drains host
actions on the SDL main thread.

The frontend callbacks must not write JSON, change the SDL window, or call game
code directly. Persistent settings capture values and queue a main-thread action;
session-only cheats publish atomic flags directly, without guest memory or I/O. The render
callback and the menu share a lock in the current integration. Running a
blocking action while that lock is held can block rendering or deadlock.

Disk I/O is not part of that lock any more. The port configuration layer records
a change in memory and a background worker coalesces the changes and writes the
file after a short debounce, so a menu action or hotkey never blocks the event
loop on the filesystem. [Configuration](configuration.md) owns the debounce and
flush contract, including the flush on the quit path.

See [Architecture](architecture.md). The ownership rule is unchanged: JSON and
SDL actions still belong on the SDL main thread. Cross-thread *reads* of the live
configuration are safe, because patch 0018 makes the runtime hand back a snapshot
copy rather than an unlocked reference; see the
[patch inventory](../patches/README.md).

## Dependency boundary

Patch 0015 gives the port ownership of JSON storage. Patch 0016 contains both
generic frontend changes and AeroGauge integration. Patch 0017 preserves the
port's direct-game presentation path after the runtime update. Patch 0018 makes
the live configuration readable from any thread. Patches 0068 and 0071 add the
generic menu touch gestures and on-screen keyboard described in
[Touch input](#touch-input).

The generic parts of patch 0016 are candidates for an upstream proposal, but no
upstream contribution has been accepted in this branch. The settings frontend
does not create a mod API. Texture paths remain RT64 asset inputs, not a
general code or asset mod system.

The release needs the files in assets/frontend/ and the RmlUi fonts beside the
executable. Windows also needs freetype.dll.

## Verification

Run the focused checks from the repository root:

~~~text
ctest --test-dir build -R "^(frontend_settings|frontend_touch_scroll|frontend_screen_keyboard|live_config_updates)$" --output-on-failure
~~~

These checks cover settings registration, persistence, Apply/Discard, merge
behavior, queued actions, the menu touch gesture and on-screen keyboard
request, and the port configuration layer. They do not prove
the visual layout, window creation, graphics-device setup, release-archive
asset discovery, physical-controller navigation, or Linux behavior.
