# Audio and accessories reference

## Audio path

The game submits N64 audio tasks. The current path is:

~~~text
translated game audio code
    -> M_AUDTASK
    -> generated aspMain RSP code
    -> AI buffer
    -> byte-order correction
    -> master gain (host copy only)
    -> SDL audio queue
~~~

The RSP input and its ROM locations are recorded in
[the ROM reference](rom.md#audio-microcode). The generated file
src/aspMain.cpp is a build product. If it is missing, regenerate it with
RSPRecomp after the first CMake configure.

The port keeps a persistent SDL audio conversion stream. This matters when
the game source rate differs from the obtained host device rate: conversion
state must survive across submitted buffers. The audio module also has a
headless virtual AI FIFO so a no-window test can exercise game-side audio
backpressure without requiring an audio device.

Device open/close use a lifecycle mutex; the audio callback never takes it.
The short device-state lock covers field snapshots and SDL queue operations,
while resampling uses a separate stream lock. These two locks never nest.
Generation changes discard PCM prepared for an old rate/device or before a
pause. Suspension clears host playback and the virtual FIFO; resume resets
the resampler lazily and re-primes the existing playback prebuffer. The
`audio_locking` regression holds slow host operations while checking that AI
feedback and lifecycle publication can still progress.

## Host queue backpressure

With a real SDL device, the feedback length is measured in guest stereo
frames. Queued host bytes are converted through the obtained channel count,
sample width, and device rate. The playback prebuffer is reserved before that
conversion so callback and resampler bursts do not starve playback or make
the guest throttle while the host queue is empty.

`func_80001CA0` subtracts the feedback length from a one-VI target, aligns
the result with `0xFFF0`, and only then clamps it to its minimum. A large SDL
batch can underflow that subtraction before the clamp. One VI already selects
the minimum, so the port caps the reported length at one VI of guest frames;
reporting more adds no useful backpressure and can request a garbage task.

Both host build scripts apply patch 0013: non-graphics RSP tasks execute on
the submitting thread before the game can reuse the task descriptor and
command buffer. A failed task still signals SP completion instead of exiting
the process. Omitting this patch on Linux allowed an audio-task failure to
terminate the game during Time Trial's Controller Pak check. The
`rsp_task_submission` test exercises the production submission code, including
task failure followed by another successful submission.

The ROM has separate paths for sequenced music and short sound clips. Both
paths eventually submit M_AUDTASK work to the same generated aspMain output.
The sequenced music loader waits for the message belonging to its own PI DMA
request. Local patch 0012 preserves that message instead of posting a null
completion value; without it, a song can remain waiting even though its ROM
read finished.

## Scheduler audio backlog

Each retrace the game's audio thread posts one audio task to the stock
libultra scheduler, and the scheduler starts it at the next retrace. The
scheduler sets doAudio only when it appends an audio task and clears it when
it starts one, so one append buys exactly one start. On console the scheduler
preempts every other thread at each retrace and the queue never holds two
audio tasks.

The port runs game threads cooperatively. A boot stall can deliver several
retraces in a burst, and the audio thread then posts two or three tasks
before the scheduler starts one. Under the stock rule that backlog never
drains. With three queued tasks, the audio thread rebuilds a command list
whose task has not started (it has three frame records but two command
lists), so the task runs another frame's commands at its own length. The
result is stale or misplaced 32-to-160-sample chunks in the AI buffers:
audible crackling for the rest of the session. Whether a session lands in
that state depends on boot timing.

`__scSchedule` is recovered in src/aero_rcp_schedule.c and calls
src/aero_audio_sched.c on entry. When an audio task
is queued and doAudio is clear, it sets doAudio, so the backlog drains on the
next RSP completion and the task latency returns to one retrace. That state
is unreachable on console, so console-timed sessions are unchanged.
AERO_AUDIO_BACKLOG_DRAIN=0 keeps the ROM rule for comparison. The addresses
are in the [ROM reference](rom.md#audio-scheduling).

## A sound player's lost frame event

The sound-effect and music players each keep one frame event queued (type 5
and type 9): a player posts the next one when it handles the last. On each
call it takes events until one has a non-zero delta. The queue holds a fixed
number of events, and `aero_post_audio_event` drops an event when none is
free. If the game posts faster than a player drains, the frame event can be
the one dropped. Once the queue drains, `aero_take_audio_event` reports type
-1 with delta 0 on every call, so with the ROM's loop the player never returns
and the audio thread stops.

`aero_run_sound_player` and `aero_run_sequence_player` call
`aero_audio_restore_frame_event` (src/aero_audio_frame_event.c) after each
take. Only for type -1 with delta 0, the empty-queue result, it makes the
current event the player's frame event and returns the player's frame time as
the delta. The player's next call then posts a frame event as usual. Any other
result passes through unchanged. The player must also return that delta in v0:
the synthesizer advances the player's next call time by it, and a zero there
would repeat the call forever.

- Addresses: the players enter at 0x80066F9C and 0x8006983C (USA), 0x80067A2C
  and 0x8006A2CC (Japan Rev A). Player offsets are the same in both regions.
- Access: on the thread that runs the player, the seam reads the 16-bit event
  type and, on an empty queue, writes that type and reads the 32-bit frame time
  in microseconds. All are big-endian guest values inside the player record
  that the caller already uses, so the seam adds no bounds check.
- Failure: the frame time is 16000 from player creation. A frame time of 0
  would still loop, as it does in the ROM with a frame event queued.
- Evidence: the log reports "a sound player lost its frame event" for the 1st,
  2nd, 4th, 8th and later doublings of the count. The stop was reproduced on
  the Miyoo build, which translates these players separately and does not use
  this seam. It has not been seen on desktop or Android.
- Removal: the seam is needed while the queue can drop a frame event. A queue
  that reserves an entry for it would replace the seam.

The ROM differential tests replace the seam with a pass-through, so they still
compare both loops with the original bodies.

Normal player audio uses SDL on the supported Windows and Linux targets. An
unavailable host device is a host setup problem; it does not prove that the
generated audio task is wrong. Use the audio statistics and RMS probes in
[debugging](../debugging.md) to separate those cases.

## Master volume and mute

The port owns a player-facing master volume and a mute switch. They live on
the port's own Audio settings page, persist in enhancements.json as
`master_volume` (0-100) and `master_muted`, and are overridable for one run
with AERO_MASTER_VOLUME. The port settings own the persistence; the audio
module owns the cross-thread gain snapshot and the host PCM conversion.

The gain is applied to the host's own copy of the submitted PCM, after the
byte-order correction and before the host conversion. Consequences that the
current implementation guarantees:

- The guest's source buffer is never written to, so a buffer the game reuses
  is never attenuated twice.
- The guest's own music, effects and announcer balance is unchanged. Nothing
  in the generated mixer is touched.
- Scaling rounds half away from zero and saturates to the int16 range. A gain
  of 1.0 is an exact pass-through and 0.0 is exact silence.
- The published gain is clamped to [0, 1]. The port attenuates; it never
  amplifies the source.

The gain is a cross-thread snapshot: the settings layer publishes it from the
SDL main thread, and the audio path reads it once per submitted buffer. A
change therefore lands on the next buffer, without a lock, without reopening
the device, and without resetting the conversion stream.

Muting silences the host output only. The game keeps synthesising at the same
cadence, the virtual AI FIFO keeps advancing, and the guest-side backpressure
is unchanged. The RMS probe reports the PCM the guest submitted, so a muted run
still shows the generated content; it is not a measurement of speaker output.

## Audio evidence

Useful checks are:

| Check | What it establishes |
| --- | --- |
| audio_playback_buffering | Host-side queue and conversion behavior |
| audio_intro_playback | Windows intro/attract playback with a real device |
| audio_task_crash | The headless generated audio path does not hit the known task failure |
| audio_sched_backlog | A queued scheduler audio backlog drains instead of persisting |
| audio_player_frame_event, audio_player_frame_event_jp | Both sound players return after losing their frame event, and queued events keep their order and times |
| audio_sequence_open | Opening a loaded music sequence reads its track offsets inside RDRAM |
| AERO_AUDIO_STATS=1 | Device rate, queue, and rebuffer information |
| AERO_AUDIO_RMS=1 | Whether submitted PCM is non-zero over time |

The full prerequisites and exact commands are in
[testing](../testing.md). Do not call a no-device headless run proof of
speaker output.

## Controller Pak

The current port exposes one virtual raw Controller Pak for Controller 1.
The image is 32 KiB and is used by the ROM's PFS calls. The default location
is under the application save directory; AERO_PAK_PATH can select an explicit
file for tests or a controlled setup.

The port also supplies a small EEPROM device through the runtime. EEPROM is
separate from the Controller Pak and must not be treated as the same save
file.

The [controllers and accessories reference](../controllers.md) describes the
input, Controller Pak, EEPROM, and rumble boundaries.

## Haptics

Game rumble requests are translated to SDL gamepad vibration. The current
player path samples one physical controller. A controller without a rumble
motor can still provide input; it simply cannot demonstrate the vibration
output. The Windows end-to-end haptics check uses the real ROM and a debugger
watch to confirm the game event reaches the port callback.

## Ownership rules

- The game owns the guest audio task and its source buffers.
- RSPRecomp owns the generated aspMain translation.
- aero_audio.cpp owns host conversion, queueing, and headless backpressure.
- SDL owns the host audio device and gamepad API.
- Save files are host data. They are not guest RDRAM and are not part of a
  save-state snapshot.

## Shutdown ordering

The audio device is released by the port, after the runtime teardown has
returned. The order matters because the guest threads are what submit PCM:

1. The shutdown request stops new guest work. The guest threads unwind, so no
   further PCM is submitted.
2. The EEPROM and settings stores are flushed.
3. The guest threads are joined. Until they have all unwound, a submission can
   still arrive from a guest thread that is still executing translated code.
4. The runtime teardown joins the graphics, VI, task, and saving threads and
   ends the renderer.
5. The port closes the audio device and destroys the SDL window.

`aero::audio::shutdown()` frees the conversion stream and closes the SDL
device. A submission that arrives after it is dropped by the device check in
`submit()`, so the device is safe to close; the ordering above exists so that
no PCM is lost on the way out, not to defend against a late submission.

When a failure crosses these boundaries, capture evidence at the boundary
before changing the next layer.
