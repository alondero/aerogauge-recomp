"""Build the HD text pack from the user's own USA ROM and, for pictures of text, a texture dump."""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

from . import baked, lettering, pack, rom_fonts

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_ROM = ROOT / "AeroGauge (USA).z64"
DEFAULT_OUT = ROOT / "build" / "hd-text" / "aerogauge-rt64-text-only.rtz"
PREVIEW_COLOR = (58, 86, 132, 255)


def font_entries(glyphs, scale):
    """Fit each font as a whole and return pack entries, a preview per font, and report lines."""
    entries, previews, report, best = {}, {}, [], {}
    for font in dict.fromkeys(glyph.font for glyph in glyphs):
        members = {}
        for glyph in glyphs:
            if glyph.font == font and not lettering.is_blank(glyph.pixels):
                members.setdefault((glyph.character, glyph.pixels.tobytes()), []).append(glyph)
        if not members:
            report.append(f"{font}: no visible characters")
            continue
        letters = [lettering.Letter(alike[0].character, alike[0].pixels) for alike in members.values()]
        style = lettering.fit(letters)
        pairs = []
        for alike, letter in zip(members.values(), letters):
            height, width = letter.pixels.shape[:2]
            drawn = lettering.render([letter], style, (width, height), scale)
            pairs.append((letter.pixels, drawn))
            path = f"fonts/{font}/{alike[0].hash:016x}.dds"
            for glyph in alike:
                if letter.likeness >= best.get(glyph.hash, -1):
                    best[glyph.hash] = letter.likeness
                    entries[glyph.hash] = (path, glyph.shift, drawn)
        previews[font] = preview(pairs, scale)
        report.append(f"{font}: {len(members)} characters, stem {style.stem:.1f}, bar {style.bar:.1f}, "
                      f"slant {style.shear:.2f}, {lettering.describe(letters)}")
    return entries, previews, report


def preview(pairs, scale, across=16):
    height = max(source.shape[0] for source, _ in pairs) * scale + 8
    width = max(source.shape[1] for source, _ in pairs) * scale + 8
    rows = -(-len(pairs) // across)
    sheet = Image.new("RGBA", (min(across, len(pairs)) * width, rows * height * 2), PREVIEW_COLOR)
    for index, (source, drawn) in enumerate(pairs):
        x, y = index % across * width + 4, index // across * height * 2 + 4
        original = Image.fromarray(source).resize((drawn.shape[1], drawn.shape[0]), Image.Resampling.NEAREST)
        sheet.alpha_composite(original, (x, y))
        sheet.alpha_composite(Image.fromarray(drawn), (x, y + height))
    return np.asarray(sheet)


def label_entries(labels, textures, scale):
    entries, pairs, report = {}, [], []
    for label in labels:
        for digest, drawn in baked.redraw(label, textures, scale).items():
            entries[digest] = (f"pictures/{digest:016x}.dds", label.shift, drawn)
            pairs.append((textures[digest], drawn))
        report.append(f"picture {label.text!r}: {lettering.describe(label.letters)}")
    return entries, preview(pairs, scale, 4) if pairs else None, report


def build(arguments):
    memory = rom_fonts.GameMemory(rom_fonts.read_rom(arguments.rom))
    glyphs, problems = rom_fonts.all_glyphs(memory)
    entries, previews, report = font_entries(glyphs, arguments.scale)
    report += problems
    if arguments.labels:
        drawn, sheet, lines = label_entries(baked.read_labels(arguments.labels), baked.load_dump(arguments.dump),
                                            arguments.scale)
        entries.update(drawn)
        report += lines
        if sheet is not None:
            previews["pictures"] = sheet
    pack.write_pack(arguments.out, entries, arguments.version)
    for name, sheet in previews.items():
        pack.write_png(arguments.out.parent / "preview" / f"{name}.png", sheet)
    report.append(f"{len(entries)} textures written to {arguments.out}")
    if not arguments.labels:
        report.append("Text drawn into pictures was not replaced: no --labels file was given")
    print("\n".join(report))


def survey(arguments):
    """Sort a dump into text already covered by the fonts and pictures a person has to read."""
    memory = rom_fonts.GameMemory(rom_fonts.read_rom(arguments.rom))
    known = {glyph.hash for glyph in rom_fonts.all_glyphs(memory)[0]}
    textures = baked.load_dump(arguments.dump)
    unread = {digest: pixels for digest, pixels in textures.items() if digest not in known}
    paths = baked.write_sheets(unread, arguments.out)
    labels = arguments.out / "labels.json"
    data = json.loads(labels.read_text(encoding="utf-8")) if labels.exists() else {}
    pictures = data.setdefault("pictures", {})
    data.setdefault("mosaics", [])
    for digest in sorted(unread):
        pictures.setdefault(f"{digest:016x}", "")
    labels.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(textures) - len(unread)} dumped textures are font characters the pack already covers")
    print(f"{len(unread)} other pictures laid out on {len(paths)} sheets in {arguments.out}")
    print(f"Fill in the text each picture shows in {labels}")


def parse(argv):
    parser = argparse.ArgumentParser(prog="python -m tools.hd_text", description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    make = commands.add_parser("build", help="write the installable texture pack")
    make.add_argument("--out", type=Path, default=DEFAULT_OUT)
    make.add_argument("--dump", type=Path, help="AERO_TEXTURE_DUMP directory that the labels refer to")
    make.add_argument("--labels", type=Path, help="labels.json naming the text in dumped pictures")
    make.add_argument("--scale", type=int, default=8, choices=range(2, 17), metavar="2..16")
    make.add_argument("--version", default="1.0.0")
    make.set_defaults(run=build)
    look = commands.add_parser("survey", help="lay out a texture dump and start its labels file")
    look.add_argument("--dump", type=Path, required=True)
    look.add_argument("--out", type=Path, default=ROOT / "build" / "hd-text" / "survey")
    look.set_defaults(run=survey)
    for command in (make, look):
        command.add_argument("--rom", type=Path, default=DEFAULT_ROM)
    arguments = parser.parse_args(argv)
    if arguments.command == "build" and arguments.labels and not arguments.dump:
        parser.error("--labels needs --dump")
    return arguments


def main(argv=None):
    arguments = parse(argv)
    try:
        arguments.run(arguments)
    except (OSError, rom_fonts.RomError, baked.LabelError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
