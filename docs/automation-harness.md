# Automation harness

The automation harness runs the real port without a human or a focused
window. It has three parts:

1. a versioned input trace format for recording and replaying controller one;
2. a native JSON result file written on every bounded exit; and
3. `tools/run_game_scenario.py`, which isolates a run, supplies the input and
   warp environment, and checks the native result.

The purpose is reproducible gameplay evidence. A scenario either proves the
expected boot, warp, rendering and input-consumption behavior or preserves the
failure artifacts needed to explain why not.

## Input traces

Traces are JSON Lines files. The first record is the header, followed by
run-length-encoded input frames and one end record:

~~~json
{"type":"header","format":"aero-input-trace","version":1,"clock":"input-read","ports":1}
{"type":"run","frames":120,"buttons":0,"stick_x":0,"stick_y":0}
{"type":"end","frames":120}
~~~

Each frame contains the N64 button bit mask and stick values. Stick values use
the normal AeroGauge input range, -80 through 80. The `input-read` clock means
one frame for each guest controller-one input read. Replays are strict:
unknown keys, duplicate keys, missing end records, mismatched frame counts,
out-of-range values, and records after `end` are rejected before the game
starts.

Recording uses:

~~~bash
AERO_INPUT_RECORD=recordings/session.jsonl ./build/aerogauge_modern
~~~

Playback uses:

~~~bash
AERO_INPUT_REPLAY=recordings/session.jsonl ./build/aerogauge_modern
~~~

Playback owns controller one. After the trace ends, controller one becomes
neutral. Set `AERO_INPUT_EXIT_ON_END=0` to keep running after that point.
`AERO_INPUT_START_DELAY=<frames>` inserts neutral input before frame zero.
Recording and playback are mutually exclusive.

## Native result files

Set `AERO_HARNESS_RESULT` to a JSON path when running the executable directly.
The port writes that file atomically on the replay-completion, maximum-VI,
watchdog, and normal runtime-return paths. It records the outcome, reason,
process exit code, VI and framebuffer-swap counts, maximum scene value, loaded
track, warp status, and input record/replay status.

A replay failure overrides the requested exit code with a failure. Recording
is finalized before the result is written, so a bounded run leaves a complete
trace rather than a partial file.

## Scenarios

A scenario is a small JSON document. The checked-in smoke example is
[scenarios/race-warp-smoke.json](../scenarios/race-warp-smoke.json):

~~~json
{
  "schema": 1,
  "name": "race warp smoke",
  "warp": "1:1",
  "max_vis": 1500,
  "timeout_seconds": 60,
  "input": {
    "replay": "../recordings/race-warp-smoke.jsonl",
    "exit_on_end": true
  },
  "expect": {
    "max_state_at_least": 5,
    "min_swaps": 1,
    "replay_complete": true
  }
}
~~~

Run it from the repository root:

~~~bash
python -B tools/run_game_scenario.py scenarios/race-warp-smoke.json
~~~

Use `--exe PATH` to select a specific executable and `--artifacts-dir PATH` to
choose the evidence directory. The runner isolates the Controller Pak and user
configuration in a temporary artifact directory, scrubs other `AERO_*` variables,
stages the replay beside the run, and preserves:

- `scenario.json` and `scenario-resolved.json`;
- `harness-environment.json`;
- `stdout.log` and `stderr.log`;
- the staged fixture list;
- the native `harness-result.json`; and
- `runner-result.json` with every failed expectation.

The runner rejects unknown scenario keys instead of silently ignoring a
misspelled expectation. `developer_env` is available for additional `AERO_*`
diagnostics, but values must be strings.

### Scripted port actions

An input trace cannot reach the port's own features. `AERO_ACTION_SCRIPT` in
`developer_env` runs them at chosen VI counts, as comma-separated `vi:action`
entries in rising order. An invalid list is ignored with a warning.

| Action | Effect |
| --- | --- |
| `restart` | Requests a quick restart, then logs whether the race clock started again |
| `menu_open`, `menu_close` | Tells the game the settings menu opened or closed, without drawing it |
| `check_freeze` | Remembers the race clock; `menu_close` then logs whether it stood still |
| `look_behind`, `look_ahead` | Holds or releases Player 1's look-behind camera |
| `check_speed` | Remembers Player 1's speed |
| `expect_faster`, `expect_slower` | Logs whether that speed has risen or fallen since |
| `one_lap` | Shortens the current race to one lap by writing the race's lap count |

Match the logged lines with `log_contains`. The checked-in scenarios cover both
experience presets, quick restart, the menu freeze, skipped qualifying,
auto-accelerate and the speed-sensitive camera.

## Current limits

- Only controller one is recorded or replayed.
- The trace is indexed by guest input reads, not directly by VI ticks. The two
  are normally aligned during gameplay, but menu or startup code can read input
  at a different cadence.
- Playback replaces input at the port boundary. Unlike the Automobili
  Lamborghini harness, it does not yet verify the final value in guest memory
  after the game's own input dispatch.
- The warp report proves that the warp seam consumed a request and which target
  it wrote. It does not prove race completion or vehicle motion.
