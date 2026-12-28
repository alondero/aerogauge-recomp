# HD texture packs

`tools/hd_text` builds two RT64 texture packs from your own ROM:

| Pack | Command | Replaces |
| --- | --- | --- |
| `aerogauge-rt64-text-only.rtz` | `build` | Lettering: fonts, menu pictures, race display, signs, and craft |
| `aerogauge-rt64-hd.rtz` | `build --full` | Every texture, including all of the above |

Install one of them, not both. The repository contains neither game textures nor
a built pack. Only the USA ROM is supported as input.

Lettering is not enlarged but set again. The letters come from two typefaces
drawn for this project after the original ones: a square, extended face with
chamfered corners, and a round one. The tool measures the stem and bar weight,
slant, color, and outline of each original font or word, then draws the new
letters inside the original letters' bounds, so spacing does not change.

Artwork, and lettering that is part of a painted sign or logo, is enlarged four
times. Each result is corrected so that every original texel keeps its average
color.

## Build a pack

Install the Python packages once:

~~~bash
python -m pip install numpy Pillow scipy xxhash ncnn
~~~

`ncnn` and the model below are optional. They run
[Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) (BSD 3-Clause), a network
that redraws artwork with plausible detail. Without them the tool traces edges,
which looks smooth but adds no detail. The `realesrgan-ncnn-py` wheel on PyPI
contains the model. Download it without installing it:

~~~bash
python -m pip download --no-deps --only-binary :all: --python-version 311 --platform manylinux1_x86_64 -d build/hd-text realesrgan-ncnn-py==2.0.0
~~~

With `AeroGauge (USA).z64` in the repository root, run one of these. Name the
wheel that was downloaded, or a folder that holds `realesrgan-x4plus.param` and
`realesrgan-x4plus.bin`:

~~~bash
python -B -m tools.hd_text build --model build/hd-text/realesrgan_ncnn_py-2.0.0-cp311-cp311-manylinux1_x86_64.whl
~~~

~~~bash
python -B -m tools.hd_text build --full --model build/hd-text/realesrgan_ncnn_py-2.0.0-cp311-cp311-manylinux1_x86_64.whl
~~~

The network runs on the CPU. The first build takes about 20 minutes on four
cores. Later builds reuse `build/hd-text/cache`. `--rom`, `--out`, and `--jobs`
choose other paths and the number of processes.

Install the pack as described in [Modding](modding.md). Place the text pack
above other texture packs in Mods, because the first pack that replaces a
texture wins.

Look at `build/hd-text/preview/` before installing. Each image shows originals
above their replacements. The printed report lists characters that matched the
original loosely, and wordings that were enlarged from the original because no
new lettering matched them well enough.

## Fonts

Every string drawn from a font table goes through `aero_draw_character`, so
replacing the characters replaces all of its uses, including text that changes
during play.

| Font | USA address | Used for |
| --- | --- | --- |
| Large | 0x8008BEBC | Course captions, race messages, pause menu |
| Message | 0x8008C31C | Race messages, times, ghost times |
| Small | 0x8008C540 | Race labels, standings, reset and error codes |
| Race, lap, and small clock | 0x8008C8C4, 0x8008C8CC, 0x8008C8D4 | Race and lap clocks |
| Place | 0x8008C5F0 | Results places |
| Time | 0x8008C6A0 | Records, results, and points |
| Notice | 0x8008C0EC | Demo notices and name entry |
| Boot caption | 0x8008BC38 | Text under the boot logos |
| Credits | pointer at 0x80082828 | Staff credits |
| Controller Pak | 0x8008FB08 | Controller Pak menus, in every text color, including the blinking note |

The tool also searches the font data range for tables not listed here and adds
any it finds as `font_<address>`. It prints `NOT REPLACED` for a font it cannot
read.

Katakana in the Controller Pak font stay as they were.

## Pictures

Most menu lettering is part of a picture, and the ROM does not say what a
picture reads. `tools/hd_text/pictures.txt` lists every menu picture and race
sprite with its address, format, size, and wording. Its header explains the
marks. Each line is one of three kinds:

- a wording, which is set again in the HD typeface;
- `art`, for logos and hand-drawn lettering, which is enlarged as drawn;
- `plain`, for pictures without lettering, which only the full pack replaces.

The game draws a picture either in tiles or whole, so the tool adds a replacement
for both forms when the picture fits in texture memory.

Race sprites and pictures with a wording are always enlarged by edge tracing,
because the network leaves traces of the old letters around the new ones. A solid
outline or drop shadow around such a wording is drawn again to fit the new letters.

## Courses, craft, and effects

`tools/hd_text/scenery.py` replays the texture commands in the course, craft, and
shared model display lists, so it finds textures without playing the game.
`SIGNS` there names the course textures that carry lettering. Skies are mostly
smoothed, because the network draws hard edges into clouds.

Some craft textures are declared larger than their image. Their hash then also
covers whatever the previous texture left in texture memory. The pack lists the
hash for every texture that can come before, which is why `rt64.json` has far
more entries than the pack has images. A leftover from three textures back is
not listed, so a craft panel can rarely show its original texture for a moment.

## Check for textures the pack misses

Run the game with `AERO_TEXTURE_DUMP` set to an empty directory, then list what
the ROM search did not find:

~~~bash
python -B -m tools.hd_text survey --dump tmp/textures
~~~

The sheets in `build/hd-text/survey/` show those pictures. To replace lettering
in one, type its text beside its hash in `labels.json` there, and build with
`--dump tmp/textures --labels build/hd-text/survey/labels.json`. A label can also
be an object:

~~~json
{
  "pictures": {
    "0123456789abcdef": "LAPTIME",
    "1123456789abcdef": {"text": "TEMP", "box": [4, 2, 30, 11]}
  },
  "mosaics": [
    {"text": "OPTIONS", "tiles": [["3123456789abcdef", "4123456789abcdef"]]}
  ]
}
~~~

`box` limits the change to left, top, right, bottom in original texels.
`mosaics` joins a picture that the game splits into tiles, given as rows.
`"shift": "half"` moves a smoothly filtered picture by half a texel.

Pictures that only the Japanese ROM contains, such as its title screen, are not
covered.

Do not commit dumps, sheets, caches, or packs. They contain game art.

## How a texture is matched

RT64 finds a replacement by hashing the texture memory a tile uses. The tool
repeats the game's texture load for every tile, then RT64's version 5 hash.
`tests/test_hd_text.py` pins that hash to values produced by RT64's own code. A
change to `HashVersion` in RT64 requires updating `tools/hd_text/rdp.py`.

~~~bash
python -B -m unittest tests.test_hd_text
~~~

The tests use a synthetic ROM and skip when the Python packages are missing.
They do not show how a pack looks in the game. Check that with your ROM.
