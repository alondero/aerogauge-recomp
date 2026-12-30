# Simulation timing reference

AeroGauge has no time step parameter. The race code assumes that it runs once
every two retrace interrupts, which is 30 times a second, and writes that
assumption into its constants. This page lists those constants and says how
each one behaves when the optional higher simulation rate is on.

Addresses are given as USA / Japan Rev A. Constants are the same in both
regions unless a row says otherwise.

## Model

One race frame is 1/30 second. It reads the controllers, updates the cars,
advances the race clock, moves the cameras, and builds one display list.

With **Simulation rate** at 60 or 120 Hz, `aero_update_race_cars`
(0x8001D218 / 0x8001D9F8) updates every car two or four times inside that
frame. Everything outside that function still runs once a frame. RT64
interpolates the picture between frames, as it does at the original rate.

This is sub-stepping, not a faster game loop:

- controllers are still read, and the CPU drivers still decide, 30 times a
  second;
- the race clock still counts 30 frames a second, so cameras, scenery, sounds,
  messages, and the countdown need no conversion;
- physics integration, wall and craft collision, hover, and steering response
  run in finer steps.

| Setting | Steps per frame | Step length |
| --- | --- | --- |
| 30 Hz (default) | 1 | 1/30 s |
| 60 Hz | 2 | 1/60 s |
| 120 Hz | 4 | 1/120 s |

The port seam is `aero_sim_steps_per_frame` in `src/aero_port_seams.h`,
implemented by `src/aero_config.cpp`. `src/aero_sim_rate.h` holds the current
step and the scaling helpers. The rate is read once at the start of a frame.

### Where the higher rate applies

| Race setup mode | Rate |
| --- | --- |
| 1 and 3 (eight-craft races), 2 and 4 (solo races), 5 (versus) | The setting |
| 0 (Time Trial), 6 (replay), 7 to 10 (demos), 11 | Always 30 Hz |

Time Trial records the player's controls once a frame, and ghosts and replays
drive a craft from that recording. A run made at one rate would leave the
track when played back at another, so these modes ignore the setting. Demos
play recorded controls too.

### What is and is not preserved

At 30 Hz the helpers return the original constants and the recovered functions
do the original arithmetic. The `rom_differential_*`, `rom_equivalence_*`, and
`car_scenes_*` tests compare it with the original code bit for bit.

At 60 and 120 Hz, results are close to retail but not identical. Settled speed,
turn rate, boost length, heat, and damage rules are the same. Finer steps
change the path through a transient, such as a landing or a wall hit, and
those differences grow over a race.

## Treatments

| Name | Meaning at N steps per frame |
| --- | --- |
| Step rate | 1/30 second becomes 1/(30N) second |
| Share | A linear amount per frame is divided by N |
| Compound | A proportional change per frame is applied as its Nth root |
| Impulse | A whole frame's effect is applied on the first step |
| First step, last step | Runs once a frame, on that step |
| Frame | Outside the car update, so it already runs once a frame |

## Car physics

`src/aero_car_physics.c`: `aero_update_car_drag` (0x8005A980 / 0x8005AD34) and
`aero_apply_car_forces` (0x8005ABE4 / 0x8005AFCC).

| Constant | Meaning | Treatment |
| --- | --- | --- |
| 0.044444446 | Thrust gained per frame while accelerating | Share |
| 0.06666666828 | Thrust gained per frame with the air brake held | Share |
| 0.17777778 | Thrust lost per frame off the throttle | Share |
| 0.2 | Side drag moves by 20% per frame toward its target | Compound |
| 30 | Wrecked craft approach 0.2 drag by 1/30 of the gap per frame | Compound |
| 20, 30, 0.009375 | Brake drag by frames held | First step, through the held-frame counter |
| Boost timer, 1 | Boost frames spent per frame | Last step |
| Settings 0x20 | Heat gained per boost frame, and overheating above 80 | Last step |
| Settings 0x20 x 0x24 | Heat lost per frame, four times that while repairing | Last step |
| 1029.6982, 514.8491, 257.42456 | Push from a wall, another craft, or the course edge | Impulse |
| 20 x 360 | Turn along a wall | Impulse |
| 90/30 | Steering strength by speed | None: it is a ratio of speeds, not a time |

The pushes are forces, but a contact normally lasts one frame, so the game
tunes them as one-frame impulses. Applying them for one short step would make
walls two or four times softer.

`src/aero_car_motion.c`: `aero_step_car_attitude` (0x8005BDA0 / 0x8005C2B8)
and `aero_integrate_car_motion` (0x8005C1A0 / 0x8005C6DC).

| Constant | Meaning | Treatment |
| --- | --- | --- |
| 1/30 | Force to velocity | Step rate |
| 30 | Torque to spin, and spin to the turn applied by `aero_rotate_car` | Step rate |
| 30, 30 | Lean and nose spring: rate, then angle | Step rate |
| 9000 | Lean and nose kick from a contact | Impulse |
| 0.5, alternating | Air brake shake, one flip per frame | First step |
| Settings 0x2C | Speed kept per frame while touching a wall | Impulse |

`aero_play_back_controls` (0x8005C95C / 0x8005CED4) indexes a recording by the
race clock and only runs in modes that stay at 30 Hz.

A recording holds one 16-bit control word per frame. An Easy Turbo boost sets
car state instead of a control, so `aero_player1_vehicle_input` marks its frame
with bit 0x1000 (`AERO_TAPE_TURBO_START` in `src/aero_control_tape.h`).
Playback clears the bit and starts the same boost.

Bit 0x1000 is not unused: it is the retail air brake control, `CONTROL_AIR_BRAKE`
in `src/aero_vehicle_controls.c`, which `aero_control_race` still reads. The port
reuses it because the retail control mapper never sets it for a player, and a
recording has no free bit. The six staff ghosts in the USA ROM do not set it, and
the Japan Rev A ROM holds the same six recordings. The cost is that a tape from
another source with the bit set starts a boost instead of an air brake.

`aero_turbo_boost_start` holds every condition for a boost, so recording and
playback accept the same frames: the car must be in the race or finished control
mode, have no boost running, be below 80 heat, and have a valid settings
pointer. Otherwise the marker is ignored. The bit is saved with a ghost on the Controller Pak. Playback
does not depend on the current Easy Turbo setting. The `control_tape` test
compares a recorded run with its playback.

## Collision

`src/aero_car_collision.c`: `aero_collide_with_walls` (0x8005EAF0 /
0x8005F300), `aero_keep_above_plane` (0x800605FC / 0x80060F64), and
`aero_stay_inside_section` (0x8005FAE0 / 0x80060348).

| Constant | Meaning | Treatment |
| --- | --- | --- |
| 1/30 | Velocity to this frame's motion | Step rate |
| 30 | Corrected motion back to velocity | Step rate |
| 1.01, 0.01 | Clearance left after a correction | Share, so the leftover speed is unchanged |
| Craft radius | Depth recovered in one frame when already past a plane | Share, for the same reason |

## Car update

`src/aero_car_update.c`: `aero_update_car` (0x80058114 / 0x80058308).

| Constant | Meaning | Treatment |
| --- | --- | --- |
| 0x1.1111111111111p-5 | Velocity to position, 1/30 as a double | Step rate |
| 2 | Surface normal approaches the support plane by 1/2 per frame | Compound |
| 5 | Ground normal approaches by 1/5 per frame | Compound |
| Effect timer, 1 and 5 | Slide effect frames | Last step |
| Settings 0x28 | Boost length in frames | Last step |
| Repair rate table | Damage repaired per frame | Last step |
| Severity x 10 | Damage per frame of contact | Last step |
| One section | Course sections a craft can cross per frame | At most one per frame |

Work that runs once a frame:

- the input callback runs on the first step, so held-frame counters, CPU
  decisions, and Time Trial recording see one call per frame;
- lighting, model rebuild, model animation, shadow, damage, rumble, and the HUD
  copy run on the last step.

State that later code reads once a frame is held for the rest of the frame:

- the first impact with a wall, another craft, or the course edge keeps its
  flag, normal, and impact speed, so sounds, sparks, rumble, and damage cannot
  miss a hit that ended in an earlier step;
- the section-changed flag stays set, which lap counting and the CPU racing
  line depend on;
- the previous-frame grounded flag keeps the value from the first step.

## Vehicle controls

`src/aero_vehicle_controls.c` runs from the input callback, once a frame.

| Function | Constant | Meaning |
| --- | --- | --- |
| `aero_step_steering` (0x8005CB50 / 0x8005D0E4), `aero_step_pitch` (0x8005CC48 / 0x8005D228) | 2.5 | Units the stick moves per frame, of 20 |
| `aero_control_countdown` (0x8005CD40 / 0x8005D36C) | slot x 30 / 8 | Frames before each craft lifts |
| `aero_control_countdown` | 1.0 | Pitch gained per frame during launch |
| `aero_control_race` (0x8005CED4 / 0x8005D520) | 60, 10 | Limits of the brake and drift frame counters |
| `aero_control_wrecked` (0x8005D14C / 0x8005D7BC) | 16 | Grounded frames before the craft settles |

`aero_cpu_wait_for_start` (0x80015594 / 0x80015EE0) uses the same slot x 30 / 8
delay, and CPU boosts default to 10 frames.
`src/aero_vehicle_input.c` records at most 0x16E3 frames.

All rows are First step.

## Race timing

`src/aero_race_timing.c` and `src/aero_race_flow.c`. All rows are Frame.

| Function | Constant | Meaning |
| --- | --- | --- |
| `aero_measure_frame_time` (0x8001D7F0 / 0x8001E02C) | none | Lap and race time come from the processor counter, not from a frame count |
| `aero_update_racer_lap` (0x8001D8D0 / 0x8001E148) | speed / 30 | Distance added per frame |
| `aero_update_racer_lap` | 80 | Frames a lap message shows |
| `aero_update_race_cars` (0x8001D218 / 0x8001D9F8) | 160, 30 | Frames before a wreck fades, and the fade |
| `aero_update_countdown` (0x80016890 / 0x80017234) | 105, 150, 195 | Ready, set, and go frames |
| `aero_update_countdown` | 11 | First frame that accepts a skip |
| `aero_update_race_progress` (0x80016464 / 0x80016DE8) | 205 | Frame the go message ends |
| `aero_update_race_progress` | limit x 30 | Demo length in frames |
| `aero_update_race_warnings` (0x8001E218 / 0x8001EA88) | 30, 21 | Frames between warning sounds |
| `aero_enter_race_phase` (0x800162C0 / 0x80016C58) | 200, -100, 30, 8 | Finish wait, exit counter, fade, and pause cooldown |

## Cameras

`src/aero_camera_motion.c`. All rows are Frame. The cameras follow a craft
that is drawn once a frame, so running them more often would change what the
player sees without making it smoother.

| Function | Constant | Meaning |
| --- | --- | --- |
| `aero_circle_car_camera` (0x80007AB0 / 0x80007F50) | 0.8 | Degrees per frame |
| `aero_approach_grid_camera` (0x80007BB0 / 0x80008040) | 110; 15 | Frame it hands over; approach steps |
| `aero_flyby_grid_camera` (0x80007D08 / 0x8000819C) | 179, 280; 0.6 | Cut frames; units per frame |
| `aero_inspect_car_camera` (0x80007FA0 / 0x8000843C) | 76, 151; 1.2, 0.6; 5 | Sweep frames; degrees per frame; approach steps |
| `aero_ride_car_camera` (0x80008330 / 0x800087DC) | 1, 3, 5 | Approach steps |
| `aero_follow_car_camera` (0x800084AC / 0x8000896C), `aero_follow_car_far_camera` (0x800085F0 / 0x80008AB4) | 1, 5, 10, 30 | Approach steps |

An approach of k steps moves 1/k of the remaining distance per frame.

## Course animation

`src/aero_course_animation.c`. All rows are Frame. Every pose is a function of
the race clock, with no state of its own, so the period in seconds is the
number of frames divided by 30.

| Function | Frames |
| --- | --- |
| `aero_bob_upright_billboard` (0x8000A0A8 / 0x8000A6C8) | 90 |
| `aero_pulse_course_red` (0x80009EE0 / 0x8000A508) | 128 |
| `aero_pulse_course_blue` (0x8000A5B0 / 0x8000ABD4), `aero_pulse_course_pale` (0x8000BC04 / 0x8000C2C4) | 32 |
| `aero_blink_course_object` (0x8000A350 / 0x8000A974) | 64, with 3-frame blinks for 39 |
| `aero_cycle_course_lights` (0x8000A164 / 0x8000A78C) | 32 steps of 4 |
| `aero_fade_course_primaries` (0x8000A9FC / 0x8000B044) | 101, in stages of 17 |
| `aero_sweep_course_left` (0x8000A728 / 0x8000AD54) and the other sweeps | Flash of 33 |
| `aero_fly_course_shadow` (0x8000BCB0 / 0x8000C36C) | 128, with a keyframe every 16 |
| `aero_scroll_course_water` (0x80009F88 / 0x8000A5AC), `aero_scroll_course_lava` (0x8000BEDC / 0x8000C5C8) | 128 |
| `aero_scroll_lap_board` (0x8000C5B4 / 0x8000CCCC) | 64 |
| `aero_rock_course_yaw` (0x8000A65C / 0x8000AC7C) | 1800 |
| `aero_rock_course_pitch` (0x8000A808 / 0x8000AE44) and its opposite | 120 |
| `aero_nod_course_object` (0x8000C3D0 / 0x8000CAE0), `aero_spin_course_yaw` (0x8000C4EC / 0x8000CC04) | 180 |
| `aero_spin_course_object_by_parameter` (0x8000A8F4 / 0x8000AF38) | Its parameter, or 360 |
| `aero_spin_course_pitch` (0x8000CC14 / 0x8000D324) | 360 |
| `aero_spin_course_roll` (0x8000C120 / 0x8000C808) | 140 |
| `aero_spin_swaying_course_object` (0x8000C1EC / 0x8000C8E8) | 400 and 300 |
| `aero_spin_course_lights` (0x8000C4AC / 0x8000CBC4) and its variants | 128, in stages of 32 |

## Other race code

| Source | Constants | Treatment |
| --- | --- | --- |
| `src/aero_car_lighting.c` | Cycles of 30, 50, and 60 frames; approaches of 1 and 3 steps | Last step |
| `src/aero_car_lod.c` | Moving parts approach by 5 steps | Last step |
| `src/aero_race_sounds.c` | Engine pitch falls 0.03 per frame; a boost sounds when its timer is full | Frame |
| `src/aero_impact_effects.c` | Flash 3, flame 8, spark 15 frames | Frame |
| `src/aero_car_effects.c` | Spark 7, spray 16 frames | Frame |
| `src/aero_race_messages.c` | Blinks of 20 frames, results page of 300 | Frame |

The boost timer is spent on the last step so that a full timer is still
visible to `aero_update_boost_sound` (0x80003288 / 0x800033F4) at the start of
the next frame.

## Changing this code

- A new per-frame constant inside the car update needs one of the treatments
  above and a row on this page.
- Keep the one-step path arithmetically identical to the original. Multiplying
  or dividing by one is safe; rewriting an expression is not.
- `sim_rate` checks the higher rates without a ROM. See
  [Testing](../testing.md).
