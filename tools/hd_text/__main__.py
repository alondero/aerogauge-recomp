"""Build the HD text pack, or a pack of every texture, from the user's own USA ROM."""
import argparse
import json
import os
import sys
from concurrent import futures
from pathlib import Path

import numpy as np
from PIL import Image

from . import artwork, baked, lettering, pack, pictures, rom_fonts, scenery, upscaler

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_ROM = ROOT / "AeroGauge (USA).z64"
DEFAULT_OUT = ROOT / "build" / "hd-text" / "aerogauge-rt64-text-only.rtz"
DEFAULT_FULL_OUT = ROOT / "build" / "hd-text" / "aerogauge-rt64-hd.rtz"
PREVIEW_COLOR = (58, 86, 132, 255)
ART_SCALE = 4
SHEET_PICTURES = 48


def draw_font(font, glyphs, scale):
    """Fit one font as a whole and return its pack entries, a preview, and a report line."""
    members, entries = {}, []
    for glyph in glyphs:
        if not lettering.is_blank(glyph.pixels):
            members.setdefault((glyph.character, glyph.pixels.tobytes()), []).append(glyph)
    if not members:
        return entries, None, [f"{font}: no visible characters"]
    letters = [lettering.Letter(alike[0].character, alike[0].pixels) for alike in members.values()]
    style = lettering.fit(letters)
    pairs = []
    for alike, letter in zip(members.values(), letters):
        height, width = letter.pixels.shape[:2]
        drawn = lettering.render([letter], style, (width, height), scale)
        pairs.append((letter.pixels, drawn))
        path = f"fonts/{font}/{alike[0].hash:016x}.dds"
        entries += [(letter.likeness, glyph.hash, (path, glyph.shift, drawn)) for glyph in alike]
    return entries, preview(pairs, scale), [
        f"{font}: {len(members)} characters, {style.face}, stem {style.stem:.1f}, bar {style.bar:.1f}, "
        f"slant {style.shear:.2f}, {lettering.describe(letters)}"]


def draw_picture(memory, picture, scale, enlarge):
    source = pictures.source_pixels(memory, picture)
    if picture.kind == "type" or isinstance(picture, pictures.Sprite):
        enlarge = artwork.enlarge
    else:
        scale = ART_SCALE
    if getattr(picture, "cover", None):
        name, *corner = picture.cover
        cover = next(other for other in pictures.read_catalogue() if other.name == name)
        drawn = pictures.enlarge_under(source, pictures.source_pixels(memory, cover), *corner, scale, enlarge)
        problems = []
    else:
        drawn, _, problems = pictures.redraw(picture, source, scale, enlarge)
    entries, names = [], {}
    for digest, part in pictures.pieces(memory, picture, drawn, scale):
        name = names.setdefault(part.tobytes(), f"pictures/{picture.name}_{len(names)}.dds")
        entries.append((1.0, digest, (name, picture.shift, part)))
    return entries, (source, drawn), problems


def draw_texture(texture, enlarge):
    drawn = enlarge(texture.pixels, ART_SCALE, texture.wrap)
    if texture.is_sky:
        drawn = upscaler.soften(drawn, texture.pixels, ART_SCALE)
    paint = "" if texture.paint is None else f"_{texture.paint}"
    path = f"textures/{texture.group}/{texture.address & 0xFFFFFF:06x}{paint}_{min(texture.hashes):016x}.dds"
    return [(1.0, digest, (path, "half", drawn)) for digest in texture.hashes], (texture.pixels, drawn), []


def preview(pairs, scale, across=16):
    height = max(source.shape[0] for source, _ in pairs) * scale + 8
    width = max(source.shape[1] for source, _ in pairs) * scale + 8
    rows = -(-len(pairs) // across)
    sheet = Image.new("RGBA", (min(across, len(pairs)) * width, rows * height * 2), PREVIEW_COLOR)
    for index, (source, drawn) in enumerate(pairs):
        x, y = index % across * width + 4, index // across * height * 2 + 4
        size = source.shape[1] * scale, source.shape[0] * scale
        sheet.alpha_composite(Image.fromarray(source).resize(size, Image.Resampling.NEAREST), (x, y))
        sheet.alpha_composite(Image.fromarray(drawn).resize(size, Image.Resampling.LANCZOS), (x, y + height))
    return np.asarray(sheet)


def label_entries(labels, textures, scale):
    entries, pairs, report = {}, [], []
    for label in labels:
        for digest, drawn in baked.redraw(label, textures, scale).items():
            entries[digest] = (f"pictures/{digest:016x}.dds", label.shift, drawn)
            pairs.append((textures[digest], drawn))
        report.append(f"picture {label.text!r}: {lettering.describe(label.letters)}")
    return entries, preview(pairs, scale, 4) if pairs else None, report


def run_all(jobs, workers):
    """Run independent drawing jobs side by side, keeping their order."""
    if workers == 1:
        return [function(*arguments) for _, function, *arguments in jobs]
    with futures.ProcessPoolExecutor(workers) as pool:
        waiting = [pool.submit(function, *arguments) for _, function, *arguments in jobs]
        return [result.result() for result in waiting]


def list_jobs(memory, glyphs, arguments, enlarge):
    jobs = []
    for font in dict.fromkeys(glyph.font for glyph in glyphs):
        jobs.append((f"font_{font}", draw_font, font, [glyph for glyph in glyphs if glyph.font == font],
                     arguments.scale))
    for picture in pictures.read_catalogue():
        if arguments.full or picture.kind != "plain":
            jobs.append(("menus", draw_picture, memory, picture, arguments.scale, enlarge))
    for texture in scenery.all_textures(memory):
        if arguments.full or texture.has_text:
            jobs.append((texture.group, draw_texture, texture, enlarge))
    return jobs


def build(arguments):
    memory = rom_fonts.GameMemory(rom_fonts.read_rom(arguments.rom))
    glyphs, report = rom_fonts.all_glyphs(memory)
    model = upscaler.find_model(arguments.model) if arguments.model else None
    enlarge = upscaler.Upscaler(model, arguments.out.parent / "cache")
    jobs = list_jobs(memory, glyphs, arguments, enlarge)
    entries, previews, best = {}, {}, {}
    for (group, *_), (drawn, shown, lines) in zip(jobs, run_all(jobs, arguments.jobs)):
        report += lines
        for likeness, digest, entry in drawn:
            if likeness > best.get(digest, -1):
                best[digest], entries[digest] = likeness, entry
        if group.startswith("font_"):
            previews[group] = shown
        else:
            previews.setdefault(group, []).append(shown)
    if arguments.labels:
        drawn, sheet, lines = label_entries(baked.read_labels(arguments.labels), baked.load_dump(arguments.dump),
                                            arguments.scale)
        entries.update(drawn)
        report += lines
        previews["labels"] = sheet
    pack.write_pack(arguments.out, entries, arguments.version, arguments.full)
    write_previews(arguments.out.parent / "preview", previews)
    files = len({path for path, _, _ in entries.values()})
    report.append(f"{files} images for {len(entries)} textures written to {arguments.out}")
    if model is None:
        report.append("Artwork was enlarged by edge tracing: give --model for detailed results")
    print("\n".join(report))


def write_previews(folder, previews):
    for name, sheet in previews.items():
        if isinstance(sheet, list):
            ordered = sorted(sheet, key=lambda pair: pair[0].shape)
            for index in range(0, len(ordered), SHEET_PICTURES):
                pack.write_png(folder / f"{name}_{index // SHEET_PICTURES}.png",
                               preview(ordered[index:index + SHEET_PICTURES], 2, 8))
        elif sheet is not None:
            pack.write_png(folder / f"{name}.png", sheet)


def survey(arguments):
    """Sort a dump into text already covered by the fonts and pictures a person has to read."""
    memory = rom_fonts.GameMemory(rom_fonts.read_rom(arguments.rom))
    known = {glyph.hash for glyph in rom_fonts.all_glyphs(memory)[0]}
    for picture in pictures.read_catalogue():
        known |= {digest for digest, _ in pictures.pieces(memory, picture, pictures.source_pixels(memory, picture), 1)}
    known |= set().union(*(texture.hashes for texture in scenery.all_textures(memory)))
    textures = baked.load_dump(arguments.dump)
    unread = {digest: pixels for digest, pixels in textures.items() if digest not in known}
    paths = baked.write_sheets(unread, arguments.out)
    labels = arguments.out / "labels.json"
    data = json.loads(labels.read_text(encoding="utf-8")) if labels.exists() else {}
    wordings = data.setdefault("pictures", {})
    data.setdefault("mosaics", [])
    for digest in sorted(unread):
        wordings.setdefault(f"{digest:016x}", "")
    labels.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(textures) - len(unread)} dumped textures are already covered from the ROM")
    print(f"{len(unread)} other pictures laid out on {len(paths)} sheets in {arguments.out}")
    print(f"Fill in the text each picture shows in {labels}")


def parse(argv):
    parser = argparse.ArgumentParser(prog="python -m tools.hd_text", description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    make = commands.add_parser("build", help="write the installable texture pack")
    make.add_argument("--out", type=Path, help="pack to write (default: under build/hd-text)")
    make.add_argument("--full", action="store_true", help="replace every texture, not only lettering")
    make.add_argument("--model", type=Path, help="folder or wheel holding the Real-ESRGAN x4plus ncnn model")
    make.add_argument("--jobs", type=int, default=os.cpu_count() or 1, help="processes to draw with")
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
    if arguments.command == "build" and arguments.out is None:
        arguments.out = DEFAULT_FULL_OUT if arguments.full else DEFAULT_OUT
    return arguments


def main(argv=None):
    arguments = parse(argv)
    try:
        arguments.run(arguments)
    except (OSError, rom_fonts.RomError, baked.LabelError, pictures.PictureError, upscaler.ModelError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
