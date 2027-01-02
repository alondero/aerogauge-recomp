# Configuration

The port and runtime use several JSON files. Graphics and enhancement settings
are created with defaults on the first run; `controls.json` is created when the
Controls page first saves its bindings. The mod manager creates `mods.json` and
`mod_config/` when it initializes.

- graphics.json stores renderer, window, and visual enhancement settings.
- enhancements.json stores gameplay assists and per-player rumble preferences.
- controls.json stores keyboard and controller bindings and per-player profile selections.
- mods.json stores installed package enablement and order.
- mod_config/ stores per-package settings.
- mods/ contains installed packages.
- gamecontrollerdb.txt (optional, user-supplied) adds custom SDL game-controller mappings on startup.

The [Cheats](cheats.md) page is session-only. Both toggles start off on each
application launch; no cheats.json is loaded or written.

The files live in the application directory:

| Host | Directory |
| --- | --- |
| Windows | %LOCALAPPDATA%/AeroGaugeRecomp |
| Linux | $XDG_CONFIG_HOME/AeroGaugeRecomp, or ~/.config/AeroGaugeRecomp |
| Android | App-private `files/AeroGaugeRecomp` (use the launcher’s save backup action) |
| Portable mode | `recompdata` beside the executable, when portable.txt exists beside the executable |

Two subfolders sit beside the settings files:

- logs/ holds the per-session log files described in [Debugging](debugging.md#logs).
- crashes/ holds native crash reports. A report is written only when the
  process actually crashes.

Portable mode is enabled by creating an empty file named portable.txt beside
the executable before launch. The file only needs to exist. Its contents are
ignored. User data moves to `recompdata` beside the executable. A `--data`
command-line path or `RECOMPLAUNCHER_DATA` takes precedence over portable mode.

## Command-line and launcher integration

Desktop builds accept these launcher-facing arguments:

| Argument | Effect |
| --- | --- |
| `--rom <path>` or `--rom=<path>` | Selects the ROM non-interactively |
| `--game <path>` or `--game=<path>` | Alias of `--rom` |
| `--data <path>` or `--data=<path>` | Selects the single application data directory |
| `--no-update-check` | Accepted for launcher compatibility; currently a no-op because the port has no self-updater |

A positional ROM path as the first non-option argument remains supported for
existing scripts. A flagged `--rom` or `--game` path wins over the positional
form. Explicit ROM input is authoritative: startup does not open the first-run
picker for it, and an unreadable, wrong-sized, unsupported, or corrupted file
exits non-zero after reporting a one-line error. The ROM still must be one of
the exact dumps listed in the [README](../README.md#required-rom).

`--data` moves normal player and launcher-managed data: settings, saves, the validated ROM
copy, logs, crash reports, renderer storage, and cache data. The directory is
created if needed; if it cannot be created, startup exits non-zero before
opening the game. `RECOMPLAUNCHER_DATA` supplies the same directory when
`--data` is absent. The command line wins when both are present. RecompLauncher
and compatible launchers pass the install-local `recompdata` folder through
this mechanism.

## Desktop ROM import

With no positional or explicit `--rom`/`--game` path, startup checks conventional `AeroGauge (USA)` filenames
in `.z64`, `.n64`, then `.v64` order, followed by the same extensions for
`AeroGauge (Japan) (Rev A)` in dual-region builds. It checks that ordered set
in the working directory, then beside the executable. It then tries cached USA,
then cached Japan Rev A. Only a successfully validated candidate is selected.
The first valid local ROM takes precedence over any cached ROM.

When none validates, desktop launches offer **Browse…** and **Quit**. Browse
opens a native file picker. An invalid selection explains the reason and offers
Browse again; Quit or cancelling the picker exits successfully. An explicit
first argument or `--rom`/`--game` path is authoritative: a bad argument reports an error without trying
a different ROM or opening the picker. Headless and Android startup never open
desktop dialogs; Android retains its launcher import. If the desktop picker
cannot start, pass the full ROM path as the first argument or use one of the
conventional filenames in the working directory or beside the executable.

The runtime normalizes and hashes the complete ROM before keeping an imported
copy in the application data directory as `aerogauge.us.z64` or
`aerogauge.jp.rev_a.z64`. These are private game data, not distributable release
files. Startup verifies the stored copy before game threads start. A missing,
wrong-sized, unsupported or corrupted ROM cannot start the game. Cached imports
can be removed while the app is closed to repeat first-run setup; ordinary
game saves remain in the separate `saves` subfolder.

## Graphics quality

**Graphics quality** and **Track visibility** each stage several graphics.json
values through the page's Apply/Discard flow. Neither is saved under its own
key; the menu works out the current choice from the values below and shows
Custom when they match no choice.

| Graphics quality | res_option | ds_option | msaa_option | hpfb_option | force_full_lod | Track visibility |
| --- | --- | --- | --- | --- | --- | --- |
| Low | Original | 1 | None | Off | false | Original |
| Standard | Shipped default | Shipped default | Shipped default | Shipped default | false | Whole circuit |
| High | Shipped default | Shipped default | MSAA4X | Shipped default | true | Whole circuit |

Anti-aliasing is lowered to the best level the renderer supports. Low also sets
`rr_option=Original`. Standard and High change the frame rate only if it was
Original, to the shipped default. Frame rate does not affect which choice the
menu shows. Window, aspect ratio, HUD, and troubleshooting settings are untouched.

| Track visibility | full_track | draw_distance_scale |
| --- | --- | --- |
| Original | false | 1 |
| Extended | false | 100 |
| Whole circuit | true | 100 |

A scale of 0 or anything from 100 up counts as 100 when the menu picks a label.
Other combinations show Custom and are kept until the player picks a choice.
Neither option changes the game's simulation cadence.

## Experience presets

**Experience preset** at the top of the Graphics page sets the whole game up in
one step. It is not stored: the menu compares the current values with the table
below and shows Custom when they match neither preset. A new installation starts
as Custom, with the defaults listed on this page.

| Setting | Authentic 1997 | Modern 2026 |
| --- | --- | --- |
| res_option, ds_option | Original, 1 | Auto, unchanged |
| ar_option, hr_option | Original, Original | Expand, Clamp16x9 |
| msaa_option, hpfb_option | None, Off | MSAA4X or the best supported, Auto |
| rr_option | Original | Display |
| Track visibility | Original | Whole circuit |
| force_full_lod | false | true |
| simulation_rate | 30 | 60 |
| easy_turbo_boost, easy_turbo_boost_player2 | false | Unchanged |
| camera_base_fov, camera_chase_distance, camera_chase_height | 80, 1, 0 | 80, 1, 0 |
| camera_dynamic_fov, camera_dynamic_fov_strength | false, unchanged | true, 70 |
| camera_shake_strength, camera_bank_follow | 0, 0 | 40, 35 |
| camera_ultrawide_fov_scaling | false | true |
| skip_qualifying | Off | MidPack |
| pause_on_menu, quick_restart | false | true |
| custom_lap_count, mirror_mode, unlock_all_content | 0, false, false | Unchanged |
| analog_triggers, auto_accelerate_p1, auto_accelerate_p2 | false | Unchanged |
| flight_coach | Off | Hints |
| post_process_preset | Off | Modern |
| texture_filtering, anisotropic_filtering | N64ThreePoint, Off | ModernBilinear, 16x |
| upscale_2d | ScaledOnly | All |
| atmospheric_haze | Original | Subtle |
| enhanced_craft_lighting | Off | Reflective |
| fx_quality | Original | High |
| drs_enabled | false | Unchanged |
| hud_style | Classic | Modern |
| music_pack | Empty (original songs) | Unchanged |

Volumes, control bindings, rumble, tilt steering, the window, `vi_filtering`,
the performance overlay, the other `drs_` settings and the other `hud_` settings
belong to neither preset.

`AERO_EXPERIENCE_PRESET=authentic` or `modern` applies a preset for one run
without changing any file, and locks the settings it covers. For each setting
the first of these wins:

1. the setting's own environment variable;
2. `AERO_EXPERIENCE_PRESET`;
3. the stored JSON value;
4. the default.

## graphics.json

The normal file contains the following keys. Enum values are case-sensitive.

| Key | Values or type | Default | Meaning |
| --- | --- | --- | --- |
| res_option | Auto, Original, Original2x | Auto | Internal resolution |
| wm_option | Windowed, Fullscreen | Windowed | Startup window mode |
| hr_option | Original, Clamp16x9, Full | Clamp16x9 | HUD aspect behavior |
| api_option | Auto, D3D12, Vulkan, Metal | Auto | Graphics API request |
| ar_option | Original, Expand, Manual | Expand | 3D aspect behavior |
| msaa_option | None, MSAA2X, MSAA4X, MSAA8X | MSAA2X | Anti-aliasing |
| rr_option | Original, Display, Manual | Display | Presentation rate |
| hpfb_option | Auto, On, Off | Auto | High-precision framebuffer |
| rr_manual_value | integer | 60 | Target when rr_option is Manual |
| ds_option | integer | 1 | Resolution multiplier used by RT64 |
| developer_mode | true or false | false | RT64 developer tools |
| window_width | integer from 320 to 7680 | 1600 | Window width |
| window_height | integer from 240 to 4320 | 900 | Window height |
| texture_pack | path or empty string | empty | Legacy RT64 directory or .rtz override, ahead of Mods packs; hidden from Settings. Clear to use Mods alone. |
| texture_dump | directory or empty string | empty | RT64 texture dump destination |
| widescreen_fog_match | true or false | true | 3P/4P fog matching enhancement |
| widescreen_sky_match | true or false | true | 3P/4P sky matching enhancement |
| draw_distance_scale | 0, or a number from 1 to 10000 | 100 | Far-plane multiplier; the menu sets it through Track visibility |
| full_track | true or false | true | Register all course geometry; the menu sets it through Track visibility |
| force_full_lod | true or false | false | Maximum car model detail and no car distance cutoff |
| post_process_preset | Off, Subtle, Modern, Neon, Custom | Off | Bloom, speed blur, filmic colour and vignette in race views |
| bloom_intensity | integer 0 to 100 | 45 | Bloom strength; used by Custom only |
| speed_blur_strength | integer 0 to 100 | 40 | Blur at the screen edges at speed; used by Custom only |
| tonemap_mode | Off, ACES | ACES | Filmic colour curve; used by Custom only |
| vignette_strength | integer 0 to 100 | 25 | Darker corners; used by Custom only |
| texture_filtering | N64ThreePoint, ModernBilinear, Nearest | N64ThreePoint | Texture smoothing |
| anisotropic_filtering | Off, 4x, 8x, 16x | 16x | Affects HD texture packs only; applies after a restart |
| upscale_2d | Original, ScaledOnly, All | ScaledOnly | Which menu and race display images are drawn at full resolution |
| vi_filtering | Linear, PixelAA, Nearest | PixelAA | How a low-resolution picture is stretched to the window |
| atmospheric_haze | Original, Subtle, Cinematic, Off | Original | Distance haze; Original is the game's own fog. See the [renderer reference](reference/renderer.md) |
| enhanced_craft_lighting | Off, Standard, Reflective | Off | Craft lighting; see [Craft lighting and effects](frontend.md#craft-lighting-and-effects) |
| fx_quality | Original, Enhanced, High | Original | Exhaust ribbons, wingtip trails, sparks and spray; Original adds nothing to the game's own effects |
| perf_overlay | Off, Minimal, Detailed, Graph | Off | Performance figures on top of the game; F3 steps through them |
| perf_overlay_corner | TopLeft, TopRight, BottomLeft, BottomRight | TopRight | Where the figures are drawn |
| drs_enabled | true or false | false | Dynamic resolution: lowers the 3D picture's resolution when the GPU misses the target |
| drs_target_fps | Display, 60, 120, Manual | Display | The rate to protect; Display follows rr_option |
| drs_manual_fps | integer 30 to 360 | 60 | Target when drs_target_fps is Manual |
| drs_min_scale | 0.5 to 1 | 0.6 | Lowest share of the normal resolution |
| drs_max_scale | 0.75 to 2 | 1 | Highest share of the normal resolution |

The current settings menu exposes the common graphics settings on the supported
Windows, Linux, and Android paths. Android omits desktop-only window, API, and
texture-dump controls. Texture packs are managed through Mods; see
[Modding](modding.md#legacy-texture-pack-setting) to migrate an old override.
Some keys, including the 3P/4P fog and sky options, are
currently easiest to edit by hand.

The draw-distance scale has two special values:

- 1 is the original game's far plane.
- 0 means no finite far-plane clip.

**Full detail on distant craft** is an advanced Graphics option, saved as
`force_full_lod`, and follows Apply/Discard. It keeps cars at their near-detail
model and removes the separate 750-unit car cutoff. Near-camera and viewing-angle
culling remain active. Track visibility still sets the far clipping distance;
use Extended or Whole circuit to see distant cars.
This option does not change course geometry or texture mipmapping.
`AERO_FORCE_FULL_LOD=1` or `0` overrides the saved value for a run and disables
the menu control. More detailed distant cars can cost performance.

The default of 100 is an enhancement, not a measured promise that every
course is correct at every distance. Full-course geometry is also
experimental. Use false for both settings when comparing the port with the
original visibility behavior.

The current port accepts the enum names supplied by
[N64ModernRuntime's configuration header](https://github.com/N64Recomp/N64ModernRuntime/blob/main/ultramodern/include/ultramodern/config.hpp).
That does not make every upstream option supported on every AeroGauge host.
For example, this branch has no supported macOS window path.

## enhancements.json

The file contains the gameplay, camera, audio, rumble and motion settings:

| Key | Values | Default | Meaning |
| --- | --- | --- | --- |
| easy_turbo_boost | true or false | false | Enables Player 1's Boost Start and R-button Turbo assist |
| easy_turbo_boost_player2 | true or false | false | Enables Player 2's Boost Start and R-button Turbo assist |
| rumble_player1 | object (fields below) | All strengths 100; events enabled | Player 1's feedback preferences |
| rumble_player2 | object (fields below) | All strengths 100; events enabled | Player 2's feedback preferences |
| gyro_player1 | object | See below | Player 1's motion steering preferences |
| gyro_player2 | object | See below | Player 2's independent motion steering preferences |
| simulation_rate | 30, 60, or 120 | 30 | Craft physics and collision steps per second; other values mean 30 |
| master_volume | integer 0 to 100 | 100 | Host master volume percentage; 0 mutes the game |
| master_muted | true or false | false | Silences the game's music, effects and announcer |
| camera_base_fov | number 60 to 110 | 80 | Race camera field of view in degrees; split-screen views scale by the same proportion |
| camera_dynamic_fov | true or false | false | Widens the view with speed and Turbo |
| camera_dynamic_fov_strength | integer 0 to 100 | 70 | At 100, up to 15 degrees for speed and 8 for Turbo |
| camera_shake_strength | integer 0 to 100 | 0 | Shake on Turbo and on collisions |
| camera_chase_distance | number 0.7 to 1.4 | 1 | Multiplies the chase camera's distance |
| camera_chase_height | number -1 to 2 | 0 | Raises or lowers the chase camera |
| camera_bank_follow | integer 0 to 100 | 0 | How far the horizon leans with the craft |
| camera_ultrawide_fov_scaling | true or false | false | Trims the vertical view on screens wider than 16:9 |
| skip_qualifying | Off, RandomGrid, MidPack, Pole | Off | Starts Single Race and Grand Prix from the chosen place |
| pause_on_menu | true or false | false | Freezes the race while the settings menu is open |
| quick_restart | true or false | false | Adds Retry to the pause menu in every race |
| custom_lap_count | integer 0 to 20 | 0 | Laps in a race; 0 keeps the original length |
| mirror_mode | true or false | false | Flips every circuit from the next race; never applies to Time Trial |
| unlock_all_content | true or false | false | Makes every craft and circuit selectable without changing saved progress |
| analog_triggers | true or false | false | Right trigger accelerates and left trigger brakes, in proportion |
| auto_accelerate_p1, auto_accelerate_p2 | true or false | false | Holds that player's throttle during a race |
| flight_coach | Off, Hints, Full | Off | Boost, Turbo and engine heat prompts for Player 1 |
| flight_coach_learned | integer 0 to 15 | 0 | Lessons Hints has retired. The port writes it; turning the coach on from Off clears it |
| hud_style | Classic, Modern, Minimal, Off | Classic | The race display. Classic is the original; see [Race display](frontend.md#race-display) |
| hud_speed_unit | KMH or MPH | KMH | Speed unit on the Modern and Minimal displays |
| hud_scale | integer 50 to 150 | 100 | Size of the Modern and Minimal displays in percent |
| hud_opacity | integer 20 to 100 | 100 | Opacity of the Modern and Minimal displays in percent |
| hud_show_splits | true or false | true | Shows each third of a lap against the best lap of the session |
| volume_music, volume_sfx, volume_engine, volume_announcer | integer 0 to 100 | 100 | Volume of each part of the mix, under the master volume |
| music_crossfade_ms | integer 250 to 500 | 400 | Length of a music pack's cross-fade into the final lap |
| music_pack | text | empty | Id of the selected [music pack](music-packs.md); empty plays the original songs |

Settings > Camera & HUD, Gameplay and Audio edit the new keys, and changes apply at
once. Choice names in both files and in environment variables ignore case. An
invalid value keeps the default, and a number outside its range is clamped.
Races with a custom length, skipped qualifying or mirrored circuits keep the
rest of the original rules; best lap and course records are not taken from a
race with a custom length.

Each rumble object contains:

| Field | Values | Default | Meaning |
| --- | --- | --- | --- |
| strength | integer 0 to 100 | 100 | Overall percentage of existing motor amplitude; 0 mutes the player |
| collision_enabled | true or false | true | Enables collision feedback |
| collision_strength | integer 0 to 100 | 100 | Collision percentage, multiplied by overall strength |
| turbo_enabled | true or false | true | Enables active Turbo feedback |
| turbo_strength | integer 0 to 100 | 100 | Turbo percentage, multiplied by overall strength |

Use Settings > Rumble & Motion to edit these live. The collision and Turbo
sliders are under Show advanced settings. At 0% they store the matching
`_enabled` field as false and keep the last strength. Missing or invalid fields keep their
defaults; integer percentages outside the range are clamped. Settings belong
to the player slot, so changing a controller or profile keeps the preferences.
AERO_RUMBLE=0 and AERO_RUMBLE_TURBO=0 are global launch gates that retain the
saved values. See [Controllers](controllers.md#rumble) for event priority.

The assist preserves the game's own boost timer, heat, and overheat logic. It
only adds the input path described in the [README](../README.md).

Settings > Gameplay > Simulation rate edits `simulation_rate`, and a change
applies from the next race frame. The default matches the original game. Time
Trial, replays, and demos always run at 30 because recorded controls depend on
it. This is not the display frame rate. See the
[simulation timing reference](reference/simulation-timing.md).

Each gyro object contains `enabled` (boolean, default false), `sensitivity`
(number 0.25 to 4, default 1), and `dead_zone` (degrees 0 to 5, default 2).
Missing or invalid keys use defaults; finite out-of-range numbers are clamped.
Settings > Rumble & Motion saves these preferences independently of Easy Turbo.
Calibration and sensor identity are never saved. See
[gyro steering](controllers.md#optional-gyro-steering) for calibration,
supported sensor paths, lifecycle behavior, and manual-input priority.

The master volume and the mute switch are edited on the port's own
Settings > Audio page. The port owns the persistence; the audio module applies
the gain to the host output only, so the game's own music/effects/announcer
balance is unchanged. Percentages outside 0-100 are clamped, and the port never
amplifies the source. AERO_MASTER_VOLUME overrides the saved percentage for one
run without changing the file. See the
[audio reference](reference/audio.md#master-volume-and-mute) for the boundary.

## controls.json

The in-game Controls page owns this file. It stores the RecompFrontend input
profiles and controller associations. Use the page rather than editing this
file by hand; its schema is owned by the frontend dependency and may change
with the controls configuration version.

## Environment variables

Environment variables are useful for tests and repeatable investigations.
They are not a second settings UI. When a variable corresponds to a JSON
setting, its value wins for that run.

### Player and normal-launch settings

| Variable | Values | Effect |
| --- | --- | --- |
| AERO_PAK_PATH | file path | Uses this raw Controller Pak image instead of the default save path |
| AERO_CONTROLLER_PAK | 0 or another value | 0 disables the virtual Controller Pak |
| AERO_RUMBLE | 0 or another value | 0 disables gamepad vibration |
| AERO_RUMBLE_TURBO | 0 or another value | 0 disables the Turbo part of vibration |
| AERO_TEXTURE_PACK | directory or RT64 pack path | Loads texture replacements at startup |
| AERO_TEXTURE_DUMP | directory path | Asks RT64 to write used texture data there |
| AERO_FOG_MATCH_1P | 0 or 1 | Overrides the 3P/4P fog matching option |
| AERO_SKY_MATCH_1P | 0 or 1 | Overrides the 3P/4P sky matching option |
| AERO_DRAW_DISTANCE_SCALE | number | Overrides draw_distance_scale |
| AERO_FULL_TRACK | 0 or 1 | Overrides full_track |
| AERO_FORCE_FULL_LOD | 0 or 1 | Overrides force_full_lod |
| AERO_EASY_TURBO | 0 or 1 | Overrides Player 1's easy_turbo_boost |
| AERO_EASY_TURBO_P2 | 0 or 1 | Overrides Player 2's easy_turbo_boost_player2 |
| AERO_SIM_RATE | 30, 60, or 120 | Overrides simulation_rate; other values mean 30 |
| AERO_MASTER_VOLUME | 0 to 100 | Overrides the saved master_volume percentage; 0 mutes the game |
| AERO_EXPERIENCE_PRESET | authentic or modern | Applies an [experience preset](#experience-presets) for this run |
| AERO_CAMERA_BASE_FOV, AERO_CAMERA_DYNAMIC_FOV, AERO_CAMERA_DYNAMIC_FOV_STRENGTH, AERO_CAMERA_SHAKE, AERO_CAMERA_CHASE_DISTANCE, AERO_CAMERA_CHASE_HEIGHT, AERO_CAMERA_BANK_FOLLOW, AERO_CAMERA_ULTRAWIDE_FOV | As the JSON setting | Override the matching `camera_` setting; AERO_CAMERA_SHAKE sets camera_shake_strength and AERO_CAMERA_ULTRAWIDE_FOV sets camera_ultrawide_fov_scaling |
| AERO_SKIP_QUALIFYING, AERO_PAUSE_ON_MENU, AERO_QUICK_RESTART, AERO_CUSTOM_LAP_COUNT, AERO_MIRROR_MODE | As the JSON setting | Override the setting of the same name |
| AERO_UNLOCK_ALL | 0 or 1 | Overrides unlock_all_content |
| AERO_ANALOG_TRIGGERS, AERO_AUTO_ACCELERATE_P1, AERO_AUTO_ACCELERATE_P2, AERO_FLIGHT_COACH, AERO_FLIGHT_COACH_LEARNED | As the JSON setting | Override the setting of the same name |
| AERO_HUD_STYLE, AERO_HUD_SPEED_UNIT, AERO_HUD_SCALE, AERO_HUD_OPACITY, AERO_HUD_SHOW_SPLITS | As the JSON setting | Override the setting of the same name |
| AERO_VOLUME_MUSIC, AERO_VOLUME_SFX, AERO_VOLUME_ENGINE, AERO_VOLUME_ANNOUNCER | 0 to 100 | Override the volume of one part of the mix |
| AERO_MUSIC_CROSSFADE_MS | 250 to 500 | Overrides music_crossfade_ms |
| AERO_MUSIC_PACK | pack id or absolute folder path | Overrides music_pack |
| AERO_POST_PROCESS | Off, Subtle, Modern, Neon, Custom, 0, or 1 | Overrides post_process_preset; 1 means Modern |
| AERO_BLOOM_INTENSITY, AERO_SPEED_BLUR, AERO_VIGNETTE | 0 to 100 | Override the Custom strengths |
| AERO_TONEMAP | Off or ACES | Overrides tonemap_mode |
| AERO_TEXTURE_FILTERING, AERO_ANISOTROPIC_FILTERING, AERO_UPSCALE_2D, AERO_VI_FILTERING, AERO_ATMOSPHERIC_HAZE | As the JSON setting | Override the setting of the same name |
| AERO_CRAFT_LIGHTING, AERO_FX_QUALITY | As enhanced_craft_lighting and fx_quality | Override the setting |
| AERO_PERF_OVERLAY, AERO_PERF_OVERLAY_CORNER | As the JSON setting | Override the setting of the same name |
| AERO_DRS, AERO_DRS_TARGET_FPS, AERO_DRS_MANUAL_FPS, AERO_DRS_MIN_SCALE, AERO_DRS_MAX_SCALE | As drs_enabled and the other drs_ settings | Override the setting |
| AERO_HEADLESS | 1 | Skips the window and RT64 and uses the software test renderer |
| RECOMPLAUNCHER_DATA | directory path | Selects the single application data directory when `--data` is absent |

AERO_GRAPHICS_CONFIG and AERO_ENHANCEMENTS_CONFIG point the two JSON loaders
at alternate files. They are intended for tests. They are useful when a test
must not modify a developer's normal settings.

The current code accepts AERO_CONTROLLER_PAK and the rumble variables using a
simple rule: exactly 0 disables the feature; any other value leaves it on.
The option variables that end in 1 use exactly 1 for true when they are set.

### Developer and test settings

These options are developer and test controls. They are documented so a
developer can reproduce a run, not because they are a supported player
interface.

| Variable | Form | Effect |
| --- | --- | --- |
| AERO_AUTOSTART | 1 | No-op. Starts the game, which is already the default; retained because run scripts still set it |
| AERO_LAUNCHER | 1 | Opens the desktop launcher before the game starts, with its Start Game, Settings, and Mods options; any other value, including 0, starts the game |
| AERO_WARP | track or track:craft | One-shot race warp; track is 1-6 and craft is 1-10 |
| AERO_WARP_AT | vi:track or vi:track:craft | Schedules a warp at a VI count |
| AERO_STATE_FILE | file path | F7/F8 save-state slot |
| AERO_STATE_SAVE | file path | One-shot settled-frame save |
| AERO_STATE_SAVE_SCENE | scene number | Scene for the automatic save; default 5 |
| AERO_STATE_SAVE_DELAY | VI ticks | Extra wait after the save scene becomes eligible |
| AERO_STATE_LOAD | file path | One-shot load during startup |
| AERO_STATE_LOAD_SCENE | scene number | Scene for the automatic load; default 3 |
| AERO_STATE_LOAD_DELAY | VI ticks | Extra wait after the load scene becomes eligible |
| AERO_MODERN_MAX_VIS | positive integer | Exit after this many VI ticks |
| AERO_QUIT_AFTER_MS | positive milliseconds | Requests the coordinated quit this long after startup |
| AERO_SHUTDOWN_JOIN_MS | positive milliseconds | Deadline for the coordinated guest-thread join; default 5000 |
| AERO_MODERN_INPUT | button hex[:stick x[:stick y]] | Held N64 input for a headless run |
| AERO_MODERN_INPUT_AFTER | vi:button hex:stick x:stick y | Replaces the held test input at a VI |
| AERO_INPUT_PULSE | button hex:period:duty[:start vi[:count]] | Repeated button pulses for menu tests |
| AERO_INPUT_SCRIPT | comma-separated vi[@zero-based controller]:button hex[:stick x:stick y] states | Timed input sequence for menu tests; each state persists until the next state |
| AERO_INPUT_RECORD | file path | Records final controller-one input as a versioned JSON Lines trace |
| AERO_INPUT_REPLAY | file path | Replaces controller-one input with a versioned JSON Lines trace |
| AERO_INPUT_START_DELAY | nonnegative input-read frames | Inserts neutral input before replay frame zero |
| AERO_INPUT_EXIT_ON_END | 0 or 1 | Controls whether completed playback exits; default 1 |
| AERO_HARNESS_RESULT | file path | Writes the native automation result JSON on bounded exits |
| AERO_AUDIO_STATS | present | Prints audio device and queue statistics |
| AERO_AUDIO_RMS | present | Prints a periodic RMS value for submitted PCM, and `music=` for the music pack mix |
| AERO_AUDIO_BACKLOG_DRAIN | 0 | Keeps the ROM scheduler's one-audio-start-per-append rule |
| AERO_HARNESS_LOG | 1 | Enables low-rate thread diagnostics; an alias for the `--verbose` switch |
| AERO_LOG_DIR | file path | Replaces the directory that holds the session log and crash reports |
| AERO_FRAME_LOG | file path | Logs slow graphics and VI timing events; the VI log adds .vi |
| AERO_CRASH_SYMBOLS | file path | Adds a symbol-table search path for crash reports |
| AERO_CRASH_TEST | text | Injects a deliberate crash for crash-report testing |
| AERO_LIGHTING_SELFTEST | present | Runs the no-ROM software-renderer lighting test |
| LAMBO_THREAD_TRACE | present | Enables the legacy thread-message trace in local runtime patch 0001 |
| RT64_MATCH_DEBUG | 1 or 2 | Enables local interpolation-match diagnostics; 2 is more verbose |
| AERO_RT64_WORKERS | raster,ubershader,texture | Sets RT64's background worker counts for a measurement; 0 keeps a pool's automatic count |

Desktop runs start the game automatically, whether or not an automation
variable such as AERO_MODERN_MAX_VIS, AERO_WARP, AERO_WARP_AT, or
AERO_CRASH_TEST is set. AERO_LAUNCHER=1 is the only way to open the launcher,
and it takes precedence over every other variable. The launcher's game options
also offer a start-game-or-load-ROM choice, so use AERO_LAUNCHER=1 for a run
that has to select a ROM. AERO_LAUNCHER=0 and AERO_AUTOSTART=1 are retained
no-op aliases for the default. See the [settings frontend](frontend.md) for
what the launcher and the Mods tab can each reach.

### Renderer and display-list probes

The following variables are for ROM and renderer investigations. They can
write large dumps to the current directory, so set an explicit output name
and remove the files after a run.

| Variable | Form | Effect |
| --- | --- | --- |
| AERO_WS_RETAG | 0 or another value | Disables or enables the widescreen HUD retag pass |
| AERO_WS_TRACE | 1 or 2 | Logs HUD gate and rectangle classification |
| AERO_SHADOW_TRACE | present | Logs racer-shadow depth corrections |
| AERO_WS_NEEDLE_DX | number | Replaces the measured widescreen needle shift |
| AERO_WS_INTRO | 0 or another value | Disables or enables the race-intro widescreen pass |
| AERO_SCENE_OVERSCAN | 0 or another value | Disables or enables full-screen scene overscan removal |
| AERO_FT_SECTIONS | 0 or another value | Selects full-track section registration |
| AERO_FT_OBJECTS | 0 or another value | Selects full-track object registration |
| AERO_FT_ZONE_MASK | hexadecimal mask | Limits full-track registration to selected zones |
| AERO_FT_TRACE | present | Logs full-track course rebuilds and how much of the course each view draws |
| AERO_FT_CULL | 0 or compare | 0 draws the whole circuit in every view; compare switches culling on and off every 8 frames |
| AERO_SHADER_CACHE | 0 or off | Neither reads nor writes the shader cache |
| AERO_PERF_TRACE | present | Logs the performance overlay's figures once a second, also while it is hidden |
| AERO_FX_TRACE | present | Logs how many effect vertices and triangles a view draws |
| AERO_DL_SKIP_DL | comma-separated hex addresses | Replaces selected RT64 display-list calls with no-ops |
| AERO_SWRENDER_NO_FOG | 1 | Omits fog in a software-renderer capture |
| AERO_PROJ_PROBE | present | Logs software-renderer projection observations |
| AERO_DL_INSPECT | present | Enables one-shot display-list summary logic |
| AERO_DL_INSPECT_STATE | number | Display-list inspect threshold |
| AERO_RACE_DL_DUMP | base name | Writes a race display-list and RDRAM dump |
| AERO_DL_DUMP_AT | send_dl count | Uses a send count instead of the unmapped state probe |
| AERO_DL_GEOMSET | positive integer | Logs a display-list geometry set at that stride |
| AERO_MENU_DL_TRACE | present | Logs menu display-list command counts |
| AERO_MENU_DL_DUMP | screen number | Writes one menu display-list and RDRAM dump |
| AERO_DL_RENDER_STATE | number | Software-renderer capture threshold |
| AERO_DL_RENDER_OUT | base name | Software-renderer BMP output base name |
| AERO_DL_RENDER_EVERY | positive integer | Repeats software-renderer captures at that stride |

At present, some display-list probes still use an unmapped game-state
sentinel. Check [Debugging](debugging.md) before relying on a state-based
trigger.

LAMBO_THREAD_TRACE and RT64_MATCH_DEBUG are dependency-patch diagnostics, not
player settings. Their names are retained for compatibility with the local
patches. They are off by default and may produce timing-sensitive logs.

## Runtime variable contract

The tables above are a quick effect index. This table records the contract for
each variable named in this document. "Unset" means that the process does not
have the variable. Examples use POSIX shell syntax; in PowerShell set
$env:NAME before running the executable.

### Launch and player overrides

| Variable | Scope and accepted form | Default and precedence | Read timing | Side effect and owner | Example |
| --- | --- | --- | --- | --- | --- |
| AERO_GRAPHICS_CONFIG | Launch or test; file path | Unset uses app data graphics.json; set replaces that path | Startup config load | Reads and may write the merged JSON; src/aero_config.cpp | AERO_GRAPHICS_CONFIG=tmp/graphics.json ./build/aerogauge_modern |
| AERO_ENHANCEMENTS_CONFIG | Launch or test; file path | Unset uses app data enhancements.json; set replaces that path | Startup config load | Reads and may write the merged JSON; src/aero_config.cpp | AERO_ENHANCEMENTS_CONFIG=tmp/enhancements.json ./build/aerogauge_modern |
| AERO_CONFIG_WRITE_DEBOUNCE_MS | Launch or test; integer milliseconds | Unset uses 250; a non-numeric value, a negative value, or an overflow falls back to 250; values above 60000 are clamped | Every queued settings write | Sets how long the background writer waits for edits to stop before rewriting graphics.json or enhancements.json; src/aero_config.cpp | AERO_CONFIG_WRITE_DEBOUNCE_MS=60000 ./build/aerogauge_modern |
| AERO_PAK_PATH | Launch; file path | Unset uses the per-user saves path; set selects the Controller Pak image | Startup | Selects or creates the save-file parent; src/main.cpp and src/aero_pak.cpp | AERO_PAK_PATH=tmp/test.mpk ./build/aerogauge_modern |
| AERO_CONTROLLER_PAK | Launch; 0 or another value | Enabled when unset; exactly 0 disables it | Startup | Controls virtual Controller Pak presence; src/main.cpp and src/aero_pak.cpp | AERO_CONTROLLER_PAK=0 ./build/aerogauge_modern |
| AERO_RUMBLE | Launch; 0 or another value | Unset or nonzero values use player preferences; exactly 0 disables both players | Startup | Gates all motor output and disables Rumble controls without changing saved values; src/main.cpp | AERO_RUMBLE=0 ./build/aerogauge_modern |
| AERO_RUMBLE_TURBO | Launch; 0 or another value | Unset or nonzero values use player preferences; exactly 0 disables Turbo for both players | Startup | Gates Turbo feedback and disables Turbo controls without changing saved values; src/main.cpp | AERO_RUMBLE_TURBO=0 ./build/aerogauge_modern |
| AERO_TEXTURE_PACK | Launch or test; legacy directory or .rtz path | Unset uses the JSON value, empty by default; set wins over JSON | Startup and live texture updates | Compatibility override with priority over Mods packs; no Settings control; src/aero_config.cpp and src/rt64_renderer.cpp | AERO_TEXTURE_PACK=assets/textures ./build/aerogauge_modern |
| AERO_TEXTURE_DUMP | Launch or test; directory path | Unset uses the JSON value, empty by default; set wins over JSON | Startup and menu refresh | Gives RT64 a texture dump destination and disables the matching menu field; src/aero_config.cpp | AERO_TEXTURE_DUMP=tmp/textures ./build/aerogauge_modern |
| AERO_FOG_MATCH_1P | Launch or test; 0 or 1 | Unset uses the JSON value, true by default; set wins | Each fog-policy query | Changes the 3P/4P widescreen fog branch; src/aero_config.cpp and src/aero_hud_widescreen.c | AERO_FOG_MATCH_1P=0 ./build/aerogauge_modern |
| AERO_SKY_MATCH_1P | Launch or test; 0 or 1 | Unset uses the JSON value, true by default; set wins | Each sky-policy query | Changes the 3P/4P sky branch; src/aero_config.cpp and src/aero_hud_widescreen.c | AERO_SKY_MATCH_1P=0 ./build/aerogauge_modern |
| AERO_DRAW_DISTANCE_SCALE | Launch or test; number | Unset uses JSON, 100 by default; set wins and is clamped | Each guPerspectiveF replacement call | Changes the far-plane calculation; src/aero_config.cpp and src/aero_draw_distance.cpp | AERO_DRAW_DISTANCE_SCALE=1 ./build/aerogauge_modern |
| AERO_FULL_TRACK | Launch or test; 0 or 1 | Unset uses JSON, true by default; set wins | Each full-track policy query | Enables or disables all-course registration; src/aero_config.cpp and src/aero_full_track.cpp | AERO_FULL_TRACK=0 ./build/aerogauge_modern |
| AERO_FORCE_FULL_LOD | Launch or test; 0 or 1 | Unset uses JSON, false by default; set wins | Car visibility, model rebuild, and animation | Forces near-detail car meshes and removes their distance cutoff; src/aero_car_lod.c | AERO_FORCE_FULL_LOD=1 ./build/aerogauge_modern |
| AERO_EASY_TURBO | Launch or test; 0 or 1 | Unset uses JSON, false by default; set wins | First semantic input query | Enables the alternate Turbo and Boost Start input path; src/aero_config.cpp and src/aero_turbo_boost.c | AERO_EASY_TURBO=1 ./build/aerogauge_modern |
| AERO_SIM_RATE | Launch or test; 30, 60, or 120 | Unset uses JSON, 30 by default; set wins and any other value means 30 | First race frame | Sets craft physics steps per second in race and versus modes; src/aero_config.cpp and src/aero_race_timing.c | AERO_SIM_RATE=120 ./build/aerogauge_modern |
| AERO_MASTER_VOLUME | Launch or test; 0 to 100 | Unset uses JSON, 100 by default; set wins and is clamped | Each master gain publication | Overrides the saved host master volume; 0 mutes the game; src/aero_config.cpp and src/aero_audio.cpp | AERO_MASTER_VOLUME=0 ./build/aerogauge_modern |
| AERO_HEADLESS | Test or investigation; use 1 or any present value | Unset uses the RT64 window path when available | Startup | Skips the window and selects the software renderer; src/aero_rt64.h and src/main.cpp | AERO_HEADLESS=1 ./build/aerogauge_modern |

### Developer, headless, and crash controls

These variables have no JSON setting. Unset means no request, no probe, or no
extra output unless the row says otherwise.

| Variable | Scope and accepted form | Default and precedence | Read timing | Side effect and owner | Example |
| --- | --- | --- | --- | --- | --- |
| AERO_WARP | Developer run; track or track:craft | Unset means no warp | First game tick that can consume it | Requests a race scene through the scene driver; src/aero_warp.c | AERO_WARP=3:2 ./build/aerogauge_modern |
| AERO_WARP_AT | Headless test; vi:track[:craft] | Unset means no scheduled warp | First VI callback | Publishes one warp request at the selected VI; src/main.cpp | AERO_WARP_AT=300:3:2 ./build/aerogauge_modern |
| AERO_STATE_FILE | Developer run; file path | Unset uses aero_savestate.astate in the working directory | When F7 or F8 is used | Selects the interactive save-state slot; src/aero_savestate.c | AERO_STATE_FILE=tmp/slot.astate ./build/aerogauge_modern |
| AERO_STATE_SAVE | Headless test; file path | Unset means no automatic save | First save-state tick, then target scene | Writes one settled RDRAM snapshot; src/aero_savestate.c | AERO_STATE_SAVE=tmp/race.astate ./build/aerogauge_modern |
| AERO_STATE_SAVE_SCENE | Headless test; integer | Unset uses scene 5 | First save-state tick | Selects the scene at which AERO_STATE_SAVE may run; src/aero_savestate.c | AERO_STATE_SAVE_SCENE=5 ./build/aerogauge_modern |
| AERO_STATE_SAVE_DELAY | Headless test; integer VI ticks | Unset uses 0 | First save-state tick | Delays the automatic save after its scene gate; src/aero_savestate.c | AERO_STATE_SAVE_DELAY=30 ./build/aerogauge_modern |
| AERO_STATE_LOAD | Headless test; file path | Unset means no automatic load | First save-state tick, then target scene | Restores one RDRAM snapshot; src/aero_savestate.c | AERO_STATE_LOAD=tmp/race.astate ./build/aerogauge_modern |
| AERO_STATE_LOAD_SCENE | Headless test; integer | Unset uses scene 3 | First save-state tick | Selects the scene at which AERO_STATE_LOAD may run; src/aero_savestate.c | AERO_STATE_LOAD_SCENE=3 ./build/aerogauge_modern |
| AERO_STATE_LOAD_DELAY | Headless test; integer VI ticks | Unset uses 0 | First save-state tick | Delays the automatic load after its scene gate; src/aero_savestate.c | AERO_STATE_LOAD_DELAY=30 ./build/aerogauge_modern |
| AERO_MODERN_MAX_VIS | Headless test; positive integer | Unset uses 120 in headless mode and no cap in RT64 mode | Startup | Stops the boot harness after a VI budget; src/main.cpp | AERO_MODERN_MAX_VIS=120 ./build/aerogauge_modern |
| AERO_QUIT_AFTER_MS | Headless test or windowed check; positive milliseconds | Unset means no scheduled quit | Startup | Requests the coordinated quit, which stops the guest threads, flushes the stores, and returns through the runtime teardown; src/main.cpp | AERO_QUIT_AFTER_MS=4000 ./build/aerogauge_modern |
| AERO_SHUTDOWN_JOIN_MS | Headless test or windowed check; positive milliseconds | Unset uses 5000 | Coordinated shutdown | Deadline for the guest-thread join; a join that runs out of time falls back to the bounded exit; src/main.cpp | AERO_SHUTDOWN_JOIN_MS=2000 ./build/aerogauge_modern |
| AERO_MODERN_INPUT | Headless test; button hex[:stick x[:stick y]] | Unset adds no held input | Startup | ORs a held N64 input into every game read; src/main.cpp | AERO_MODERN_INPUT=1000 ./build/aerogauge_modern |
| AERO_MODERN_INPUT_AFTER | Headless test; startvi:button hex:stick x:stick y | Unset makes no replacement | Startup, then selected VI | Replaces the held test input atomically at one VI; src/main.cpp | AERO_MODERN_INPUT_AFTER=300:0:53:0 ./build/aerogauge_modern |
| AERO_INPUT_PULSE | Headless test; button hex:period:duty[:start vi[:count]] | Unset produces no pulses | Startup, then each VI | Generates repeatable menu button edges; src/main.cpp | AERO_INPUT_PULSE=1000:150:4:300:4 ./build/aerogauge_modern |
| AERO_INPUT_SCRIPT | Headless or windowed test; comma-separated vi[@controller]:button hex[:stick x:stick y] states, at most 128 | Unset produces no scripted input | Startup, then each VI | Replaces the addressed controller input with the latest scripted state, letting tests navigate the original menus without guest-state injection; src/main.cpp | AERO_INPUT_SCRIPT=150:1000,156:0,280:1000,286:0 ./build/aerogauge_modern |
| AERO_INPUT_RECORD | Headless or windowed test; JSON Lines output path | Unset means no recording; mutually exclusive with replay | Before the game starts, then each controller-one input read | Records the final controller-one input after the older input probes have run; src/aero_replay.cpp and src/aero_replay_runtime.cpp | AERO_INPUT_RECORD=recordings/session.jsonl ./build/aerogauge_modern |
| AERO_INPUT_REPLAY | Headless or windowed test; JSON Lines input path | Unset means no playback; mutually exclusive with recording | Before the game starts, then each controller-one input read | Replaces controller-one input with the strict trace and completes at its end record; src/aero_replay.cpp and src/aero_replay_runtime.cpp | AERO_INPUT_REPLAY=recordings/session.jsonl ./build/aerogauge_modern |
| AERO_INPUT_START_DELAY | Replay test; nonnegative input-read frames | Unset uses 0 | Replay initialization | Delays frame zero while forcing controller one neutral; src/aero_replay_runtime.cpp | AERO_INPUT_START_DELAY=30 ./build/aerogauge_modern |
| AERO_INPUT_EXIT_ON_END | Replay test; 0 or 1 | Unset uses 1 | Replay initialization | 1 exits after trace completion; 0 continues with neutral input; src/aero_replay_runtime.cpp | AERO_INPUT_EXIT_ON_END=0 ./build/aerogauge_modern |
| AERO_HARNESS_RESULT | Automated test; JSON output path | Unset writes no machine-readable result | Bounded exit before process termination | Atomically publishes outcome, timing, warp, and replay metrics; src/aero_harness_report.cpp | AERO_HARNESS_RESULT=tmp/result.json ./build/aerogauge_modern |
| AERO_AUDIO_STATS | Audio investigation; any present value | Unset means no device statistics | Audio initialization | Logs device and queue counters; src/aero_audio.cpp | AERO_AUDIO_STATS=1 ./build/aerogauge_modern |
| AERO_AUDIO_RMS | Audio investigation; any present value | Unset means no RMS output | First submitted PCM, then audio callbacks | Logs the RMS of submitted PCM; src/aero_audio.cpp | AERO_AUDIO_RMS=1 ./build/aerogauge_modern |
| AERO_AUDIO_BACKLOG_DRAIN | Audio investigation; use 0 | Unset or another value starts a stranded queued audio task | First scheduler pass | 0 disables the scheduler audio-backlog recovery for comparison; src/aero_audio_sched.c | AERO_AUDIO_BACKLOG_DRAIN=0 ./build/aerogauge_modern |
| AERO_HARNESS_LOG | Timing investigation; use 1 | Unset or another value means off | First call to the shared helper | Enables low-rate thread and renderer logs, and raises the log level to debug; src/aero_config.cpp, src/aero_log.cpp, src/main.cpp, and renderer files | AERO_HARNESS_LOG=1 ./build/aerogauge_modern |
| AERO_LOG_DIR | Logging investigation; directory path | Unset uses the logs and crashes subfolders of the app data directory | Logger initialization | Selects where the session log and crash reports are written; src/aero_log.cpp and src/aero_crash.cpp | AERO_LOG_DIR=tmp/logs ./build/aerogauge_modern |
| AERO_FRAME_LOG | Timing investigation; file path | Unset means no frame log | Each request to open a frame log | Creates or truncates the named log and optional VI log; src/aero_config.cpp | AERO_FRAME_LOG=tmp/frame.log ./build/aerogauge_modern |
| AERO_CRASH_SYMBOLS | Crash investigation; file or directory path | Unset searches the working directory and executable locations | Crash-handler startup | Adds a symbol-table search location; src/aero_crash.cpp | AERO_CRASH_SYMBOLS=aerogauge.syms.toml ./build/aerogauge_modern |
| AERO_CRASH_TEST | Crash-test run; text or any present value | Unset means no injected crash | Startup | Schedules a deliberate crash and report; src/main.cpp and src/aero_crash.cpp | AERO_CRASH_TEST=smoke ./build/aerogauge_modern |
| AERO_LIGHTING_SELFTEST | Host test; any present value | Unset runs the normal program | Before ROM loading | Runs the synthetic lighting test and exits; src/main.cpp and src/stub_renderer.cpp | AERO_LIGHTING_SELFTEST=1 ./build/aerogauge_modern |
| LAMBO_THREAD_TRACE | Runtime-patch investigation; non-empty and not 0 | Unset or 0 means off | First patched scheduler check and thread starts | Logs native thread activity; local patch 0001 | LAMBO_THREAD_TRACE=1 ./build/aerogauge_modern |
| AERO_RT64_WORKERS | Performance measurement; three comma-separated counts from 0 to 64 | Unset uses RT64's automatic counts; a malformed value is logged and ignored | Renderer startup | Sets the specialized-shader, ubershader and texture-stream worker counts through local patch 0063; 0 keeps that pool's automatic count; src/rt64_renderer.cpp | AERO_RT64_WORKERS=1,1,1 ./build/aerogauge_modern |
| RT64_MATCH_DEBUG | Renderer-patch investigation; integer 1 or 2 | Unset or 0 means off | First interpolation match call | Logs transform-match decisions; local patch 0006 | RT64_MATCH_DEBUG=1 ./build/aerogauge_modern |

### Renderer and display-list probes

The renderer probes are not player settings. Most are read once so a run is
repeatable. They can write large files or mutate a display list used by the
renderer; use them only with a saved investigation command.

| Variable | Scope and accepted form | Default and precedence | Read timing | Side effect and owner | Example |
| --- | --- | --- | --- | --- | --- |
| AERO_WS_RETAG | Renderer investigation; 0 disables, another value enables | Enabled when unset | First HUD pass | Re-emits HUD rectangles with RT64 alignment commands; src/aero_hud_widescreen.c | AERO_WS_RETAG=0 ./build/aerogauge_modern |
| AERO_WS_TRACE | Renderer investigation; 1 or 2 | Unset means off | First HUD trace call | Logs HUD gates and rectangle classes; src/aero_hud_widescreen.c | AERO_WS_TRACE=2 ./build/aerogauge_modern |
| AERO_SHADOW_TRACE | Renderer investigation; any present value | Unset means off | First RT64 display-list submission | Logs course, car, patched, and unpatched render-mode counts when they change; src/rt64_renderer.cpp | AERO_SHADOW_TRACE=1 ./build/aerogauge_modern |
| AERO_WS_NEEDLE_DX | Renderer investigation; number | Unset uses 53.333 pixels | Each shifted HUD frame | Changes the speedometer needle translation; src/aero_hud_widescreen.c | AERO_WS_NEEDLE_DX=53.333 ./build/aerogauge_modern |
| AERO_WS_INTRO | Renderer investigation; 0 disables, another value enables | Enabled when unset | Each ticker or fade draw | Adds the widescreen intro rectangle path; src/aero_race_intro.c | AERO_WS_INTRO=0 ./build/aerogauge_modern |
| AERO_SCENE_OVERSCAN | Renderer investigation; 0 disables, another value enables | Enabled when unset | Each scene viewport build | Expands only the measured full-screen scissor and background clear; src/aero_scene_scissor.c | AERO_SCENE_OVERSCAN=0 ./build/aerogauge_modern |
| AERO_FT_SECTIONS | Full-track investigation; 0 or another value | Enabled when unset; 0 selects the original section path | First section registration | Chooses section registration mode; src/aero_full_track.cpp | AERO_FT_SECTIONS=0 ./build/aerogauge_modern |
| AERO_FT_OBJECTS | Full-track investigation; 0 or another value | Enabled when unset; 0 selects the original object path | First object registration | Chooses object registration mode; src/aero_full_track.cpp | AERO_FT_OBJECTS=0 ./build/aerogauge_modern |
| AERO_FT_ZONE_MASK | Full-track investigation; hexadecimal mask | All zones when unset | First zone-mask query | Limits registered zones; src/aero_full_track.cpp | AERO_FT_ZONE_MASK=ff ./build/aerogauge_modern |
| AERO_FT_TRACE | Full-track investigation; any present value | Unset means off | Each course rebuild, and every 30 frames of a view | Logs course rebuild progress and the course commands each view draws; src/aero_full_track.cpp | AERO_FT_TRACE=1 ./build/aerogauge_modern |
| AERO_FT_CULL | Culling comparison; 0 or compare | Unset culls scenery outside the picture | First full-track view | 0 draws everything; compare alternates every 8 frames so a paused race can be checked for differences; src/aero_full_track.cpp | AERO_FT_CULL=compare ./build/aerogauge_modern |
| AERO_SHADER_CACHE | Cold-start measurement; 0 or off | Unset uses the cache | Renderer startup and exit | Neither reads nor writes the shader cache; src/rt64_renderer.cpp | AERO_SHADER_CACHE=0 ./build/aerogauge_modern |
| AERO_PERF_TRACE | Performance measurement; any present value | Unset means off | Once a second | Logs the performance overlay's figures whether or not it is shown; src/ui/aero_perf_overlay.cpp | AERO_PERF_TRACE=1 ./build/aerogauge_modern |
| AERO_FX_TRACE | Effects investigation; any present value | Unset means off | Every 30 frames of a view | Logs effect groups, vertices and triangles; src/aero_fx_overlay.cpp | AERO_FX_TRACE=1 ./build/aerogauge_modern |
| AERO_DL_SKIP_DL | RT64 investigation; comma-separated hexadecimal addresses | Unset means no rewrite | First RT64 display-list submission | Replaces matching G_DL commands with no-ops after the guest walk; src/rt64_renderer.cpp | AERO_DL_SKIP_DL=80012340 ./build/aerogauge_modern |
| AERO_SWRENDER_NO_FOG | Software-renderer investigation; use 1 | Unset means fog is on | First software render | Omits fog from software captures; src/stub_renderer.cpp | AERO_SWRENDER_NO_FOG=1 AERO_HEADLESS=1 ./build/aerogauge_modern |
| AERO_PROJ_PROBE | Software-renderer investigation; any present value | Unset means off | First software render | Logs projection observations; src/stub_renderer.cpp | AERO_PROJ_PROBE=1 AERO_HEADLESS=1 ./build/aerogauge_modern |
| AERO_DL_INSPECT | Display-list investigation; any present value | Unset means off | First display-list submission | Writes one display-list summary when its state gate is reached; src/stub_renderer.cpp | AERO_DL_INSPECT=1 ./build/aerogauge_modern |
| AERO_DL_INSPECT_STATE | Display-list investigation; integer | Unset uses state 8 | First inspection check | Sets the inspection threshold; src/stub_renderer.cpp | AERO_DL_INSPECT=1 AERO_DL_INSPECT_STATE=8 ./build/aerogauge_modern |
| AERO_RACE_DL_DUMP | Display-list investigation; output base name | Unset means no dump | First display-list submission | Writes a text display-list walk and an 8 MiB RDRAM file when its gate fires; src/stub_renderer.cpp | AERO_RACE_DL_DUMP=tmp/race ./build/aerogauge_modern |
| AERO_DL_DUMP_AT | Display-list investigation; send_dl count | Unset leaves the state gate unchanged | First display-list submission when a race dump is configured | Provides a frame-count trigger for AERO_RACE_DL_DUMP; src/stub_renderer.cpp | AERO_RACE_DL_DUMP=tmp/race AERO_DL_DUMP_AT=2500 ./build/aerogauge_modern |
| AERO_DL_GEOMSET | Display-list investigation; positive integer stride | Unset means off | First display-list submission | Logs sampled display-list geometry sets; src/stub_renderer.cpp | AERO_DL_GEOMSET=30 ./build/aerogauge_modern |
| AERO_MENU_DL_TRACE | Menu investigation; any present value | Unset means off | First display-list submission | Logs menu sprite command counts; src/stub_renderer.cpp | AERO_MENU_DL_TRACE=1 ./build/aerogauge_modern |
| AERO_MENU_DL_DUMP | Menu investigation; screen number | Unset means no dump | First display-list submission | Writes one menu display-list walk and RDRAM file; src/stub_renderer.cpp | AERO_MENU_DL_DUMP=4 ./build/aerogauge_modern |
| AERO_DL_RENDER_STATE | Software-renderer investigation; integer | Unset uses state 8 | Each capture check | Selects the software capture threshold; src/stub_renderer.cpp | AERO_DL_RENDER_STATE=8 AERO_HEADLESS=1 ./build/aerogauge_modern |
| AERO_DL_RENDER_OUT | Software-renderer investigation; output base name | Unset uses dl_render_state8.bmp | When a capture is written | Selects the BMP output name; src/stub_renderer.cpp | AERO_DL_RENDER_OUT=tmp/frame.bmp AERO_HEADLESS=1 ./build/aerogauge_modern |
| AERO_DL_RENDER_EVERY | Software-renderer investigation; positive integer | Unset or 0 captures only once | First display-list submission, then every stride | Requests numbered follow-up BMP captures; src/stub_renderer.cpp | AERO_DL_RENDER_EVERY=30 AERO_HEADLESS=1 ./build/aerogauge_modern |

## Build-only and compile-time names

These names affect tool discovery or compilation. They are not settings that
players should put in JSON or expect to work after the program starts.

| Name | Scope and accepted form | Default and precedence | Read timing | Effect and owner | Example |
| --- | --- | --- | --- | --- | --- |
| AERO_PYTHON_SCRIPTS | Windows build script; directory path | Unset searches the local Python installation, then PATH | Before CMake checks | Prepends Python's Scripts directory; build.ps1 | $env:AERO_PYTHON_SCRIPTS='path/to/python/Scripts'; .\build.ps1 |
| ROM_FILENAME | Build and CI; ROM file name | Defaults to AeroGauge (USA).z64; CI supplies the same name to both scripts | Before the ROM check | Selects the input file; build scripts and build-release.yml | ROM_FILENAME='AeroGauge (USA).z64' ./build.sh |
| Python3_EXECUTABLE | CMake configure; interpreter path | Unset searches standard interpreter names | Configure time | Selects Python 3.11+ for mod guard and ROM-backed helper generation; CMakeLists.txt | cmake -S . -B build -DPython3_EXECUTABLE=python3 |
| CMAKE_BUILD_TYPE | CMake configure; build type | Release in the host scripts; a direct configure may choose another type | Configure time | Selects compiler optimization and debug settings; CMake | cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug |
| RT64_STATIC | Internal CMake value; boolean | Set true by CMakeLists.txt | Configure time | Selects static RT64 linkage; CMakeLists.txt | cmake -S . -B build -DRT64_STATIC=TRUE |
| RT64_SDL_WINDOW_VULKAN | Internal CMake value; boolean | Set for non-Windows targets | Configure time | Selects the SDL/Vulkan window path; CMakeLists.txt | cmake -S . -B build -DRT64_SDL_WINDOW_VULKAN=TRUE |
| SDL_MAIN_HANDLED | Frontend test compile definition; no user value | Set only for the Windows frontend test | Compile time | Prevents SDL from supplying a second main entry point; cmake/Frontend.cmake | cmake -S . -B build |
| NOMINMAX | Frontend test compile definition; no user value | Set only for the Windows frontend test | Compile time | Prevents Windows headers from defining min and max macros; cmake/Frontend.cmake | cmake -S . -B build |
| _WIN32 and __linux__ | Compiler platform macros; compiler-defined | Set by the compiler for the target platform | Compile time | Select platform window, audio, and crash paths; source files | cmake -S . -B build |
| AERO_CRASH_WIN32 and AERO_CRASH_POSIX | Internal source macros; no user value | Defined by aero_crash.cpp from the platform | Compile time | Selects the crash-report implementation; src/aero_crash.cpp | cmake -S . -B build |

## File errors and live writes

If a JSON file is missing, the port writes a complete file using defaults. If
an individual key is missing or has the wrong type, that key keeps its
default. A malformed JSON file is left untouched and defaults are used in
memory. Fix or delete the malformed file yourself.

A settings change is not written by the thread that drains the SDL event loop. A
menu action or hotkey records the change in memory, and a background I/O worker
writes it once the edits stop. Every change restarts a 250 ms window, so a run of
clicks or a slider drag costs one file round trip instead of one per edit.

The trade-off is latency against write volume. A window that restarts on every
change means a continuously manipulated setting is not written until the user
stops; a fixed-rate window would write on a bound instead, at the cost of one
round trip per window during the same interaction. Continuous input is the case
here, so the debounce wins, and the exit flush covers the rest.

Both files are still written inline at startup, so they exist before the game
starts. Pending writes are flushed on the normal exit paths, including the
SDL_QUIT path and the headless VI cap.

A crash does not flush. The crash handler ends the process from a signal or
exception context where taking a lock is not safe, so a crash discards whatever
was still inside the debounce window.

The worker re-reads the file before merging, so a hand edit made while the game
is running is preserved exactly as before. A malformed file is still left
untouched.

AERO_CONFIG_WRITE_DEBOUNCE_MS overrides the debounce window. It exists for tests
that need to observe an unwritten change; a value of 0 writes as soon as the
worker wakes. A malformed value, such as trailing characters or an overflow,
falls back to the default rather than silently meaning something else.

The runtime's live graphics configuration is safe to read from any thread. Local
runtime patch 0018 makes `ultramodern::renderer::get_graphics_config()` return a
snapshot copy taken while the runtime's configuration mutex is held, so a
menu-thread `set_graphics_config()` cannot change a configuration a game, VI, or
graphics thread is reading. See the
[patch inventory](../patches/README.md).
