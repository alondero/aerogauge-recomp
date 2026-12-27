# HD text pack

`tools/hd_text` builds `aerogauge-rt64-text-only.rtz`, a texture pack that
redraws the game's lettering at eight times its original size. The letters come
from a typeface drawn for this project after the original one: square and
extended, with chamfered corners, an open 4, and flat-sided 6 and 9. The tool
measures each original font's stem and bar weight, slant, color, and dark
outline, then draws the new letters inside the original letters' bounds, so
spacing does not change.

The pack is made from your own ROM. The repository contains neither game
textures nor a built pack. Only the USA ROM is supported as input.

## Build the pack

Install the Python packages once:

~~~bash
python -m pip install numpy Pillow xxhash
~~~

With `AeroGauge (USA).z64` in the repository root, run:

~~~bash
python -B -m tools.hd_text build
~~~

`--rom` and `--out` choose other paths. The default output is
`build/hd-text/aerogauge-rt64-text-only.rtz`. Install it as described in
[Modding](modding.md) and place it above other texture packs in Mods, because
the first pack that replaces a texture wins.

Look at `build/hd-text/preview/` before installing. Each image shows a font's
original characters above their replacements. The printed report lists, for each
font, the characters that matched the original loosely and those that had no
usable design. The latter keep their original shape with smoothed edges.

## Text that this covers

Every string drawn from a font table goes through `aero_draw_character`, so
replacing the characters replaces all of its uses, including text that changes
during play.

| Font | USA address | Used for |
| --- | --- | --- |
| Large | 0x8008BEBC | Course captions, race messages, pause menu |
| Message | 0x8008C31C | Race messages, times, ghost times |
| Small | 0x8008C540 | Race labels, standings, reset and error codes |
| Lap label | 0x80082B40 | Lap messages |
| Clock, small clock | 0x8008C8CC, 0x8008C8D4 | Race and lap clocks |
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

## Text drawn into pictures

Much of the game's lettering is part of a picture, and the ROM does not say what
those pictures read. They include the TOTAL TIME, LAPTIME, TEMP, DAMAGE, and
GLPS panels, race banners, craft and course names, menu headings and labels,
option values, and the title screen. **A plain `build` does not replace them.**
They need a texture dump and a label for each picture:

1. Run the game with `AERO_TEXTURE_DUMP` set to an empty directory, and visit
   every screen whose text you want to replace. RT64 only dumps what it draws.
2. Lay the pictures out on numbered sheets:

~~~bash
python -B -m tools.hd_text survey --dump tmp/textures
~~~

3. Open the sheets in `build/hd-text/survey/`. In `labels.json` there, type the
   text of each picture beside its hash. Leave pictures without text empty.
   Running `survey` again keeps existing labels and adds new pictures.
4. Build with the labels:

~~~bash
python -B -m tools.hd_text build --dump tmp/textures --labels build/hd-text/survey/labels.json
~~~

A label can also be an object, for a picture that holds more than text:

~~~json
{
  "pictures": {
    "0123456789abcdef": "LAPTIME",
    "1123456789abcdef": {"text": "TEMP", "box": [4, 2, 30, 11]},
    "2123456789abcdef": ""
  },
  "mosaics": [
    {"text": "OPTIONS", "tiles": [["3123456789abcdef", "4123456789abcdef"]]}
  ]
}
~~~

- `box` limits the change to left, top, right, bottom in original texels. Use
  one whenever a picture has artwork beside its text. Inside the box, a picture
  with no transparency gets a plain background blended from the box's left and
  right edges.
- `mosaics` joins a picture that the game splits into tiles, given as rows.
- `shift` may be `"half"` if a smoothly filtered picture lands half a texel
  away from its original position. The default is `"none"`.
- `\n` separates lines.

Do not commit dumps, sheets, or packs. They contain game art.

## How a character is matched

RT64 finds a replacement by hashing the texture memory a tile uses. The tool
repeats the game's texture load for every character, then RT64's version 5 hash.
`tests/test_hd_text.py` pins that hash to values produced by RT64's own code. A
change to `HashVersion` in RT64 requires updating `tools/hd_text/rdp.py`.

~~~bash
python -B -m unittest tests.test_hd_text
~~~

The tests use a synthetic ROM and skip when the Python packages are missing.
They do not show how the pack looks in the game. Check that with your ROM.
