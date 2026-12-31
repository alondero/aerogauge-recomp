# Controllers and accessories

This page records the current input and device boundaries. The default player
bindings are in the [README](../README.md).

## Player behavior

The port exposes two virtual N64 controllers. Before assignment, keyboard
and gamepads use the existing Player 1 profiles and Player 2 is neutral.
Open Controls > Assign players and press a button on each gamepad in player
order, or use the keyboard for one player. Confirm, then use each player's
Edit Profile to change its bindings. Two gamepads, including identical pads,
or a keyboard and a gamepad can drive independently. To share one keyboard,
assign it to Player 1, then choose the plus-keyboard button for Player 2. The
second profile starts unbound; edit it to choose keys that do not overlap
Player 1's bindings. The shared-keyboard editor offers Clear bindings; a sole
keyboard player offers Reset to defaults. Android touch input belongs to Player 1.

Both virtual ports stay responsive even when unassigned or disconnected.
The ROM caches controller presence during initialization and repacks responsive
physical ports into consecutive player slots in func_800092C4 (Japan Rev A:
0x8000982C). Keeping a vacant port neutral permits assignment after boot and
prevents Player 2 moving into Player 1's record when Player 1 disconnects.
Ports 3 and 4 remain absent. Select the original game's 2 Players mode for
split-screen racing; assigning devices alone does not change the game mode.

Each player starts with its own controller profile copied from the existing
single-player bindings. A sole keyboard on either port inherits existing keys;
a second shared-keyboard profile starts empty. Profile mappings and selections are saved in
controls.json when leaving the Controls page. Device assignments last for the
current process only. Reassign after restarting the application. Unplugging
leaves that slot neutral and does not give its inputs or rumble to another player.

On Windows, Linux, and Android, a returning SDL controller automatically resumes
its assigned slot and selected profile when its driver supplies the same nonempty
serial number and model GUID. Serial availability depends on the controller,
connection type, and SDL driver; this is conditional support on all three hosts.
Two identical models can restore independently when their serials differ.
Device indices, SDL instance IDs, paths, and model GUIDs alone are never used to
guess which physical controller returned. Changing transport (for example, USB
to Bluetooth) may change the identity and require manual assignment.

If the serial is missing or two connected devices have reported the same
identity, use Controls > Assign players. The disconnected player's card asks
you to do this if the controller does not return. A duplicate identity disables
automatic restoration for that identity until the application exits, even if
one duplicate is unplugged. Manual assignment always remains available and
replaces the previous reservations. Restoration waits while assignment is in
progress; cancelling assignment retains the old reservations. Keyboard,
shared-keyboard, and Android Player 1 touch routing are unchanged. Physical
reservations are not written to controls.json or restored across launches.

The gamepad path uses SDL's standard game-controller mapping. A connected
controller without a rumble motor can still provide input.

### Custom and unmapped controllers (gamecontrollerdb.txt)

Controllers that are not in SDL's built-in database (such as generic USB pads
or retro adapters) need an SDL game-controller mapping before AeroGauge can
detect them. On desktop startup, the port loads optional `gamecontrollerdb.txt`
files from:

1. the executable directory, then
2. the per-user [application directory](configuration.md) (Windows, Linux, or
   portable mode).

Later entries override earlier ones for equivalent mapping keys, and
`SDL_GAMECONTROLLERCONFIG` remains available for one-off command-line overrides.
On Android, the app-private application directory is also checked on startup,
but it is only developer-accessible: the release launcher provides no mapping
import screen for APK users.

Each line in `gamecontrollerdb.txt` must end with a matching, comma-terminated
platform tag such as `platform:Windows,` or `platform:Linux,`; SDL's file
parser silently ignores untagged lines.

When writing or adapting a mapping for an N64-style pad, target AeroGauge's
controller defaults: SDL `a`/`b`/`start`, `leftshoulder`/`rightshoulder` for
L/R, `lefttrigger` for Z, `leftx`/`lefty` for the stick, `dpup`/`dpdown`/
`dpleft`/`dpright` for the D-pad, and signed `rightx`/`righty` directions for
the C buttons. Leave `back` unassigned if the controller has no Select button
and use `Escape` or `F10` to open Settings. Any radial stick deadzone is
configured separately from SDL mapping text.

As a contributed opt-in example,
[generic-n64-windows.txt](controller-profiles/generic-n64-windows.txt) provides
three measured Windows CRC variants (`8630`, `8e4f`, `79be`) for one
transparent-red three-prong Chinese N64 USB pad (`0079:0006`). Copy its
contents into `gamecontrollerdb.txt` only if your unit matches its layout
(A/B/Start on buttons 5/4/9, Z/L/R on 8/6/7, C-up/right/down/left on 0/1/2/3,
stick on axes 0/1, D-pad on hat 0). It is not bundled automatically because
incompatible pads share `0079:0006`, CRCs do not guarantee layout, no
Linux/Android GUIDs were captured, and it has not been playtested in-game.
Older SDL builds (such as SDL 2.26.3) also fall back across CRCs on the same
base GUID, so installing this profile can change the bindings of a second
controller sharing `0079:0006` on the same installation.

The host hands the runtime a normalized stick value, not an N64-scale one.
`ultramodern`'s `convert_to_n64_range` maps that input through the N64 stick
octagon, whose cardinal inradius is 82. The port therefore normalizes stick
deflection by dividing by that inradius (`sx / 82.0`) before handing it to the
runtime, so a full-deflection stick arrives at the translated game as +-80.
Any other divisor shrinks the whole analog range that the game's steering and
its own menu thresholds are calibrated against, with no error and no log line.

## Analog triggers and auto-accelerate

**Settings > Gameplay > Analog triggers** makes the right trigger accelerate and
the left trigger brake, by as much as they are squeezed. It is off by default.
While it is on, the triggers stop acting as Drift and the R button; use the left
and right shoulders. The A and B buttons still work as full throttle and brake.

- Partial throttle scales the thrust the engine aims for. During Turbo the engine
  always gives full thrust, as in the original game.
- In Time Trial a trigger counts as fully pressed from halfway, so ghosts and
  records stay comparable with button driving.
- Input traces record the N64 buttons only, not partial trigger values.

**Auto-accelerate**, one switch per player, holds the throttle from the countdown
to the finish. Braking still slows the craft. Tapping Accelerate lifts the
throttle for three frames, so the release-and-press that starts a drift Turbo
still works.

## Look behind and quick restart

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Look behind (hold) | V | Press the left stick |
| Quick restart | Ctrl+R | Not bound |

Both can be changed for each player on the Controls page. Quick restart keeps the
craft, course and grid. Ctrl+R always works. **Retry in the pause menu** only
controls the extra pause menu entry.

## Flight coach

**Flight coach** shows Player 1 how to use the boosts the game never explains:

- **Boost Start:** hold Accelerate and Brake through the countdown, then release
  Brake on GO.
- **Drift Turbo:** slide sideways, then release and press Accelerate again.
- **Engine heat:** a warning when the engine is close to overheating, and a prompt
  when the water ahead can cool it.

Hints retires each tip after three successes, and Full keeps them all. The coach
appears in single-view races only. Turning it on from Off starts the lessons over.

## Optional gyro steering

Open Settings > Rumble & Motion for each player's Tilt steering switch, which is
off by default. Turning it on reveals Steering centre and Tilt sensitivity. The
tilt dead zone is under Show advanced settings. Android phones and tablets need both
a gyroscope and accelerometer exposed by SDL. Player 1 can use the device's
motion sensors; Player 2 needs an individually assigned controller with its own
gyro and accelerometer. On desktop, assign a sensor-capable controller in
Controls. Examples include DualShock 4, DualSense, and Switch Pro controllers
when the active SDL driver exposes both sensors; support depends on the driver
and connection mode. An ordinary XInput controller does not expose these
sensors. Physical device combinations still require the acceptance checks below.

Controller capability is detected separately from active sensor reporting.
RecompFrontend opens controllers and enables their sensors on connection; when
gyro steering is enabled the port also checks reporting and activates either
sensor if needed. Activation failures leave steering neutral. Switching gyro
steering off preserves sensor reporting shared with the frontend.

1. Turn on the player's Tilt steering option.
2. Hold the device or controller raised like a steering wheel, at a comfortable
   resting angle. Keep it raised at least 30 degrees above flat.
3. Select Steering centre > Set centre and hold still for half a second. The text
   beside the option reads Hold still, then Ready.
4. Tilt left/right like a steering wheel. Return to the calibrated resting angle
   to steer straight. Sensitivity 1 reaches full steering at 30 degrees from
   neutral, sensitivity 2 at 15 degrees. The default 2-degree dead zone ignores
   small movements; sensitivity ranges from 0.25 to 4 and dead zone from 0 to 5.
5. Repeat Set centre whenever the resting angle needs changing.

Calibration measures gyro bias and the neutral angle; gravity corrects gradual
integration drift. Movement during calibration restarts its stationary interval.
Calibration is session-only: recalibrate after restart, background/resume,
display rotation, changing the sensor source, or a sensor interruption longer
than 250 ms. Android screen rotation follows the actual display rotation,
including landscape-native tablets. Holding the device flat prevents reliable
gravity-based steering and calibration will wait until it is raised.

Manual keyboard, gamepad, or touch horizontal steering takes priority over gyro.
Motion only changes the horizontal stick axis; accelerator, brake, vertical
input, drift, and Easy Turbo keep their existing controls. Opening settings
suppresses all gameplay motion while calibration can still run. Without usable
sensors, gyro controls are disabled and existing bindings work as before. An
enabled option can still be switched off after its sensor disappears.

Before player assignment, a single sensor-capable gamepad can supply Player 1.
Assign players explicitly if multiple motion controllers are attached. An
assigned sensor-capable pad takes precedence over Android device motion.
One physical sensor source never drives both players. Sensor reads and
calibration run on the SDL main thread under the frontend lock, before the
existing per-player normalized input snapshot; no guest memory is written.

## Input ownership

The input path is:

~~~text
SDL main thread
    -> RecompFrontend event pump and input state
    -> profile mapping through get_n64_input
    -> runtime input callback
    -> translated game on its game thread
~~~

SDL owns the window, event pump, and physical devices. RecompFrontend owns the
profile mapping. The SDL thread publishes a coherent input snapshot for each
player; the game thread reads these through the runtime callback. The port
serializes SDL sampling, assignment changes, and controller cleanup with the
frontend presentation lock so a device cannot be closed during sampling.
Controller identities are captured on SDL registration and copied at assignment;
restoration runs after the complete event batch and detached-handle cleanup,
before polling and publishing the next snapshot. Old rumble state is cleared
before a returning controller becomes the slot's new rumble sink.
A menu event is not proof that the same input reached the race.

The SDL bridge limits event pumping, profile sampling, controller maintenance
and rumble updates to 250 Hz, even though the runtime calls it about every
millisecond. This adds up to 4 ms of polling delay before the next runtime
callback; operating-system scheduling can add more. After a stall it pumps
once immediately and starts a fresh deadline. Guest updates and VI timing
keep their existing cadence. `input_cadence` checks the limit and recovery.

While the settings menu has focus, RecompFrontend disables gameplay mappings and
the port queues raw SDL events for the frontend. The race keeps running unless
**Pause while settings are open** is on. Closing the menu returns input to the game.

## Controller Pak and EEPROM

The port provides one raw 32 KiB Controller Pak image for Controller 1. The
image uses the ROM's PFS calls and is stored below the application save
directory. A successful block write publishes a complete image through a
temporary file and atomic replacement. A failed publication keeps the
previous image.

The format is a raw Controller Pak image. There is no emulator-container
import screen. A correctly sized image can still be rejected by the original
game's integrity checks.

EEPROM is a separate 4 Kbit save device provided by the runtime. Do not treat
the EEPROM file and the Controller Pak image as the same save.

### ROM and host boundary

The port replaces only the Controller Pak block-device calls. The game's
initialization, checksum, note allocation, file lookup, and ghost code remain
translated game code.

| ROM call | Purpose |
| --- | --- |
| 0x800742F0 | Report whether a Pak is present |
| 0x80075290 | Read one 32-byte block |
| 0x80077260 | Write one 32-byte block |

The block index is a block number, not a byte address. The ROM protects ID
blocks 1 through 6 unless the call's force argument is 1. The host keeps the
previous image when an atomic file replacement fails. The complete routing
boundary is in the [ROM reference](reference/rom.md#native-entry-points).

## Rumble

The port turns selected game events into SDL gamepad vibration. The current
events are collision damage and active Turbo for each player's assigned gamepad.
The haptics code does not write guest state. Pulse lengths are host feedback settings,
not new game mechanics.

The ROM's unused motor-test routine is not the source of current race rumble.
The car update passes the haptics seam the collision-damage value at 0x80058AD8 and the
turbo timer on each local car. The car's input callback identifies Player 1 or
Player 2; AI and replay callbacks are excluded. Feedback is sampled separately
for each assigned gamepad and cleared on reassignment, disconnection, or leaving
race gameplay. Keyboard and touch players have no gamepad rumble sink.

Open Settings > Rumble & Motion to tune Player 1 and Player 2 independently.
Each has an overall Rumble slider. Show advanced settings adds a Collision
rumble and a Turbo rumble slider; 0% turns that event off. Percentages run from
0 to 100 and all default to 100, preserving the existing feedback.
Overall strength 0 silences every motor request for that player, including
the native motor callback. Changes apply immediately and persist in
enhancements.json, independently of controller assignments and profiles.

Event strength multiplies overall strength: 50% overall and 50% collision
produce 25% of the original collision amplitude. Collision pulses take priority
over simultaneous Turbo feedback. Disabling collisions or setting their
strength to 0 allows Turbo feedback through. No event changes guest timers,
damage, heat, or Controller Pak storage.

The launch overrides remain global: AERO_RUMBLE=0 disables all feedback for
both players; AERO_RUMBLE_TURBO=0 disables only Turbo feedback for both.
Affected menu controls are disabled for that run; saved preferences are
retained. Unset switches, or values other than exactly 0, allow the saved
player settings to apply. These controls work on Windows, Linux, and Android
when the assigned SDL gamepad supports rumble; they do not vibrate the phone.

Easy Turbo + Boost Start has separate, default-off options for Player 1 and
Player 2. Existing easy_turbo_boost settings and AERO_EASY_TURBO affect Player 1;
easy_turbo_boost_player2 and AERO_EASY_TURBO_P2 affect Player 2. Each player has
its own press/release state, so a held or simultaneous Turbo press cannot
trigger the other car. The original timers, heat limits, steering, and drift
controls remain under the game's control.

Time Trial recordings include assisted boosts, so replays and ghosts repeat
them even after the setting changes. Recordings made before this was added do
not contain their boosts and still drift from the original run.

When that player's Easy Turbo is enabled, the assist reads its N64 R button
before the game maps semantic controls. With the default bindings this is the
keyboard E or R key, gamepad right shoulder, or right trigger. A remapped
control can therefore trigger both its mapped action and the assist.

Host device behavior still needs a physical-controller check. Headless tests
can verify event routing and motor requests, but they cannot prove vibration
on a real gamepad.

## Changing input or accessory code

Open a regular issue for an uncertain ROM or guest-memory finding. A useful
finding names the ROM identity, host, tool, address or field width, byte
order, owner, and a test that could disprove the hypothesis. Once confirmed,
put the lasting rule in the source comment, focused test, or this page.
