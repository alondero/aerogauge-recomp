# Music packs

A music pack replaces some or all of the game's songs with stereo recordings.
Songs that a pack does not include keep playing from the original sequence data.

## Install a pack

1. Copy the pack's folder into the `music` folder of the
   [data directory](configuration.md). A `mods` folder also works.
2. Restart the game.
3. Choose the pack under **Settings > Audio > Soundtrack**.

The original soundtrack is the default, and choosing it again takes effect at
once. `AERO_MUSIC_PACK` selects a pack for one run by its id or by the absolute
path of its folder.

The Authentic 1997 preset plays the original soundtrack. Choosing it in the
menu selects Original; `AERO_EXPERIENCE_PRESET=authentic` ignores the saved
pack for one run and keeps the selection. `AERO_MUSIC_PACK` wins over both.

## Make a pack

A pack is a folder with a `music_pack.json` manifest and its audio files:

~~~json
{
  "schema": 1,
  "id": "example.arranged",
  "name": "Arranged soundtrack",
  "author": "Example",
  "tracks": {
    "RUSHING_WIND": {
      "file": "rushing-wind.ogg",
      "loop_start_ms": 12480,
      "loop_end_ms": 141220,
      "gain_db": -2
    },
    "RUSHING_WIND_FINAL_LAP": "rushing-wind-final.ogg",
    "23": "goal.flac"
  }
}
~~~

| Manifest key | Meaning |
| --- | --- |
| `schema` | Required, `1` |
| `id` | The name the selection is saved under; the folder name when absent |
| `name`, `author` | Shown to the player; `name` falls back to the id |
| `tracks` | Required. Each key is a song name from the table below, or its number. Each value is a file name or an object |

| Track key | Default | Meaning |
| --- | --- | --- |
| `file` | required | Path relative to the pack folder. A path that leaves the folder is rejected |
| `loop` | true, except jingles | Whether the track repeats |
| `loop_start_ms` | 0 | Where the track continues after `loop_end_ms` |
| `loop_end_ms` | end of file | Where the track jumps back |
| `gain_db` | 0 | From -60 to 12 |

Ogg Vorbis, FLAC, WAV and MP3 files work, from 8 to 192 kHz with up to eight
channels; the first two channels are played. Prefer Ogg Vorbis or FLAC, whose
loop points are exact to the sample. A FLAC file must state its length, which
every encoder does unless it writes to a pipe.

Each file can be up to 64 MiB, about six minutes of uncompressed CD-quality
sound. The port keeps the compressed file in memory while it plays, and two
files during a cross-fade. A larger file is refused.

A pack with an unreadable manifest is left out of the list, and the log says
why. A track whose file is missing, damaged or too large falls back to the original song.

## Songs

| Number | Name | Number | Name |
| --- | --- | --- | --- |
| 0 | FLAME_YOUR_PAINS | 13 | LAST_TREASON_FINAL_LAP |
| 1 | LIBERATED_MIND | 14 | RUSHING_WIND |
| 2 | AFTER_THE_AERO | 15 | RUSHING_WIND_FINAL_LAP |
| 3 | MAGIC_MAKER | 16 | LUST_TO_WIN |
| 4 | PRIDE_AT_SPEED | 17 | ENGRAVE |
| 5 | PRIDE_AT_SPEED_FINAL_LAP | 18 | JOIN_HANDS |
| 6 | REACHING_HORIZONS | 19 | SONIC_PRICES |
| 7 | REACHING_HORIZONS_FINAL_LAP | 20 | LEAN_ON_INSTINCTS |
| 8 | LEASHED_AEROFORCE | 21 | GRAND_PRIX (jingle) |
| 9 | LEASHED_AEROFORCE_FINAL_LAP | 22 | RACE_START (jingle) |
| 10 | CITY_2065 | 23 | GOAL_IN (jingle) |
| 11 | CITY_2065_FINAL_LAP | 24 | RETIRE (jingle) |
| 12 | LAST_TREASON | 25 | GAME_OVER (jingle) |

## How it plays

The guest sequence player keeps running at zero volume while a track replaces
its song, so the audio microcode, its DMA traffic and the game's own timing do
not change. Each audio update hands the host the song number, whether the game
asked to start or stop it, and the game's current music volume. Fades, the
quieter pause-menu level and the in-game music option therefore apply to a
track without special cases. After a save state is loaded the host sees a
playing song it was not asked for and follows it within a second.

A loader thread reads the whole compressed file and opens the decoder; the
audio thread decodes as it plays. Tracks are resampled to the device rate and
added after the game's own audio is resampled. The player has its own resampler,
which keeps its position and recent input between blocks. `SDL_AudioStream` in
the bundled SDL 2.26.3 steps at every block, which is audible as a click. The
sum passes through a soft limiter that leaves levels below 80% untouched, and
nothing is added or limited while no track is playing.

Tracks play at half scale before `gain_db`, which places a mastered recording
near the level of the original songs. A switch to a `FINAL_LAP` song cross-fades
at equal power over `music_crossfade_ms` (250 to 500 ms). Every other change
fades out over 30 ms.

The host code is in `src/aero_music_pack.cpp`, `src/aero_music_player.cpp` and
`src/aero_music_decoder.cpp`. `src/aero_audio_buses.c` is the seam the recovered
audio code calls.
