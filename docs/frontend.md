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
port queues the raw SDL events for the frontend. The race is not paused.
Hotplug events continue to be handled. Closing the menu returns input to the
game.

The shared frontend has these pages:

| Page | Options | Save behavior |
| --- | --- | --- |
| Graphics | Resolution, window mode and size, widescreen, HUD placement, presentation rate, manual FPS, anti-aliasing, precision, graphics API, texture dump directory, and Force Full LOD | Apply saves the edited graphics fields. Discard restores the page snapshot. Graphics API, developer tools, and the dump directory take effect after restart. |
| Enhancements | Draw distance, full-course geometry, and Easy Turbo + Boost Start | Changes become permanent immediately and are written by the port configuration layer. |
| Cheats | Player 1 Infinite Damage and Always First Position | Immediate, session-only toggles. Reset on application launch; no cheats.json. See [Cheats](cheats.md). |
| Controls | Assign up to two players and edit each player's keyboard or controller profile for driving and menu actions | The frontend saves bindings to `controls.json` when the page closes. |
| Rumble | Independent overall strength and collision/Turbo enable and strength controls for each player | Changes apply immediately; the port saves them in `enhancements.json`. Global rumble launch gates disable the affected controls without replacing saved preferences. |
| Audio | Master volume percentage and a mute switch | Changes apply immediately; the port saves them in `enhancements.json`. The volume slider is disabled while muted. AERO_MASTER_VOLUME pins the level for the run. |
| Mods | Install and manage AeroGauge code packages and RT64 texture packs | The runtime stores package enablement and order in `mods.json`; code mods load at game start, while texture packs can be toggled and reordered during play. |

F11 and Alt+Enter still switch fullscreen. The shared General page is hidden
because this port does not implement all of its audio, mouse, and gyro services.
The Controls page provides Assign players and a separate profile editor for
each player. See [Controllers](controllers.md) for setup and disconnection behavior.

Full-course geometry is experimental. It can cost performance or show visual
errors. Easy Turbo changes the driving controls and is off by default.
Mod loading is experimental. If an enabled package fails at startup, the
settings overlay opens on Mods with the runtime error so the package can be
disabled before starting AeroGauge again. A failed package does not retry by
itself and does not cause a boot loop.

## Touch input

Status: **Experimental**. The menus accept touch on Android and on any SDL
platform that reports touch, such as a desktop touch screen.

SDL turns the first finger into mouse events, so a tap selects as a click does.
Patch 0068 adds what a mouse does not need:

- A vertical drag of more than 20 density-independent pixels scrolls the nearest
  vertically scrollable list under the finger. Mostly horizontal motion does not.
- Once a drag scrolls, releasing it does not click the row it started on.
- A release faster than 0.3 density-independent pixels per millisecond keeps
  the list moving with RmlUi's smooth scroll.
- Dragging past either end holds the list there and re-anchors, so reversing
  scrolls back at once.
- A press on a draggable element, such as a slider handle or a scrollbar bar,
  keeps RmlUi's own drag.
- Lifting the finger clears hover, so no row stays highlighted as if a cursor
  rested on it. Focus is unchanged.
- A focused text field asks SDL for the on-screen keyboard where SDL reports one.
  Desktop text input is unchanged.

Only events SDL marks with `SDL_TOUCH_MOUSEID` take this path. Mouse, keyboard
and controller input are unchanged. The gesture runs in the frontend's event
loop in RT64's draw hook, under the same lock as the rest of the menu. RmlUi
requests the on-screen keyboard from that loop, so `SDL_StartTextInput` and
`SDL_StopTextInput` are called there rather than on the SDL main thread. The
calls are skipped wherever SDL reports no screen keyboard, which includes the
Windows and Linux desktop builds, so in practice they reach only Android SDL.

On Android the touch pad is a separate view above the game. While the menu
owns input, `TouchControls` hides the whole pad, Menu included, and releases
any held input, so every touch reaches the menu. It reads the same published
capture state as the guest input gate (`aero::menu::captures_input()`) through
`GameActivity.nativeMenuOpen()` on each 100 ms redraw. This hand-over predates
patch 0068; the patch makes the uncovered menu usable by touch.

`frontend_touch_scroll` drives the gesture against a headless RmlUi layout; see
[Testing](testing.md#ctest). No Android device, desktop touch screen or rendered
menu was touched for this change. The on-screen keyboard and the gesture on a
device are **Unverified**.

## Environment overrides

These variables are read-only launch overrides. The matching menu option is
disabled when one is present:

- AERO_TEXTURE_DUMP
- AERO_FULL_TRACK
- AERO_FORCE_FULL_LOD
- AERO_EASY_TURBO
- AERO_EASY_TURBO_P2
- AERO_DRAW_DISTANCE_SCALE
- AERO_MASTER_VOLUME

The override wins for that run. The menu must not copy an overridden value into
the user's JSON file.

`AERO_TEXTURE_PACK` is a legacy override with priority over Mods packs. It has
no Graphics control. [Modding](modding.md#legacy-texture-pack-setting) explains
how to clear it and manage packs in Mods.

AERO_RUMBLE=0 disables the Rumble page's controls for both players;
AERO_RUMBLE_TURBO=0 disables only their Turbo controls. Other values leave
the saved strengths and switches active. Neither gate changes stored preferences.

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
the live configuration readable from any thread. Patch 0068 adds the generic
menu touch gestures described in [Touch input](#touch-input).

The generic parts of patch 0016 are candidates for an upstream proposal, but no
upstream contribution has been accepted in this branch. The settings frontend
does not create a mod API. Texture paths remain RT64 asset inputs, not a
general code or asset mod system.

The release needs the files in assets/frontend/ and the RmlUi fonts beside the
executable. Windows also needs freetype.dll.

## Verification

Run the focused checks from the repository root:

~~~text
ctest --test-dir build -R "^(frontend_settings|frontend_touch_scroll|live_config_updates)$" --output-on-failure
~~~

These checks cover settings registration, persistence, Apply/Discard, merge
behavior, queued actions, the menu touch gesture, and the port configuration
layer. They do not prove
the visual layout, window creation, graphics-device setup, release-archive
asset discovery, physical-controller navigation, or Linux behavior.
