import contextlib
import importlib.util
import io
import json
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

HAS_DEPENDENCIES = all(importlib.util.find_spec(name) for name in ("numpy", "PIL", "scipy", "xxhash"))
if HAS_DEPENDENCIES:
    import numpy as np

    from tools.hd_text import __main__ as command
    from tools.hd_text import (artwork, baked, faces, lettering, pack, pictures, rdp, rom_fonts, scenery, typeface,
                               typesetting, upscaler)

FONT_TEXT = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ .:"
TABLES = 0x80081000
IMAGE = 0x80270800


def outline(character, box):
    shape = typeface.Outline(box)
    faces.variants(character, "square")[0](shape)
    return shape


def drawn(character, width, height, stem, bar, shear=0.0):
    size = (int(np.ceil(width + shear * height)) + 2, height + 2)
    box = typeface.Box(width, height, stem, bar)
    return typeface.coverage(outline(character, box), size, (1, 1), shear)


def gray(coverage):
    return np.repeat(np.round(coverage * 255).astype(np.uint8)[..., None], 4, axis=2)


def write(rom, address, data):
    offset = rom_fonts.STATIC_ROM + address - rom_fonts.STATIC_RAM
    if address >= rom_fonts.ASSETS_RAM:
        offset = rom_fonts.ASSETS_ROM + address - rom_fonts.ASSETS_RAM
    rom[offset:offset + len(data)] = data


def synthetic_rom():
    """Give every font table one shared 4-bit intensity alphabet."""
    rom = bytearray(rom_fonts.ROM_SIZE)
    cell, rows = 16, 16
    atlas = np.zeros((rows, cell * len(FONT_TEXT)), dtype=np.uint8)
    for index, code in enumerate(FONT_TEXT):
        if chr(code) != " ":
            box = {".": (3, 3), ":": (3, 9), "I": (3, 13)}.get(chr(code), (11, 13))
            glyph = np.round(drawn(chr(code), *box, 2.6, 2.4) * 15).astype(np.uint8)
            atlas[:glyph.shape[0], index * cell:index * cell + glyph.shape[1]] = glyph
    write(rom, IMAGE, (atlas[:, ::2] << 4 | atlas[:, 1::2]).tobytes())
    write(rom, rom_fonts.FORMAT_TABLE + 9 * 12, struct.pack(">fII", 0.5, 4, 0))
    texture, text, glyphs = TABLES, TABLES + 0x20, TABLES + 0x60
    write(rom, texture, struct.pack(">IIHHIIBB", 0x01000000, 9, atlas.shape[1], rows, 0, 0, 2, 2))
    write(rom, text, FONT_TEXT + b"\0")
    for index in range(len(FONT_TEXT)):
        write(rom, glyphs + index * 12, struct.pack(">Ihhhh", texture, index * cell, 0, cell, rows))
    fonts = list(rom_fonts.FONTS.values()) + [0x80089000]
    for font in fonts:
        write(rom, font, struct.pack(">II", text, glyphs))
    write(rom, rom_fonts.CREDITS_FONT_POINTER, struct.pack(">I", 0x80089000))
    write(rom, rom_fonts.SEGMENT_1_SOURCE, struct.pack(">I", IMAGE))
    for palette in [rom_fonts.PAK_TEXT_PALETTE] + [rom_fonts.PAK_NOTE_PALETTES + index * 32 for index in range(3)]:
        write(rom, palette, struct.pack(">16H", 0, 0xFFFF, *[0] * 14))
    stride = rom_fonts.PAK_IMAGE_WIDTH // 2
    for index, character in enumerate(rom_fonts.PAK_CHARACTERS, rom_fonts.PAK_FIRST):
        ink = (drawn("O" if character == "@" else character, 7, 11, 2, 2)[:, :10] > 0.5).astype(np.uint8)
        ink = np.pad(ink, ((0, 14 - ink.shape[0]), (0, 10 - ink.shape[1])))
        for row, packed in enumerate(ink[:, ::2] << 4 | ink[:, 1::2]):
            write(rom, rom_fonts.PAK_FONT + (index % 16 * 14 + row) * stride + index // 16 * 5, packed.tobytes())
    return bytes(rom)


@unittest.skipUnless(HAS_DEPENDENCIES, "numpy, Pillow, scipy, and xxhash are required")
class HdTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rom = synthetic_rom()

    def test_hash_matches_rt64(self):
        tmem = bytes((index * 37 + (index >> 8)) & 255 for index in range(rdp.TMEM_SIZE))
        for tile, expected in RT64_HASHES:
            self.assertEqual(f"{rdp.hash_tile(tmem, rdp.Tile(*tile)):016x}", expected, tile)

    def test_font_tiles_decode_to_the_source_glyphs(self):
        memory = rom_fonts.GameMemory(self.rom)
        glyphs = {glyph.character: glyph for glyph in rom_fonts.table_glyphs(memory, {"large": 0x8008BEBC})}
        self.assertEqual(set(glyphs), {chr(code) for code in FONT_TEXT})
        expected = np.round(drawn("7", 11, 13, 2.6, 2.4) * 15).astype(np.uint8) * 17
        np.testing.assert_array_equal(glyphs["7"].pixels[:15, :13, 0], expected)

    def test_font_search_names_known_and_unknown_tables(self):
        fonts = rom_fonts.discover_fonts(rom_fonts.GameMemory(self.rom))
        self.assertEqual(fonts["credits"], 0x80089000)
        self.assertEqual(set(fonts), set(rom_fonts.FONTS) | {"credits"})

    def test_controller_pak_text_covers_every_ink_the_menu_sets(self):
        glyphs = [glyph for glyph in rom_fonts.pak_glyphs(rom_fonts.GameMemory(self.rom)) if glyph.character == "A"]
        colors = {glyph.font: tuple(glyph.pixels[glyph.pixels[..., 3] > 0][0]) for glyph in glyphs}
        self.assertEqual(colors["pak_note"], (255, 255, 255, 255))
        self.assertEqual(colors["pak_warning"], (255, 0, 0, 255))
        blinking = [glyph for glyph in glyphs if glyph.font.startswith("pak_selected")]
        self.assertEqual(len({glyph.hash for glyph in blinking}), 32)
        self.assertEqual(len({glyph.pixels.tobytes() for glyph in blinking}), 8)

    def test_unreadable_font_is_reported_and_the_rest_survive(self):
        rom = bytearray(self.rom)
        write(rom, rom_fonts.FONTS["small"], struct.pack(">II", 0x80081020, 0x90000000))
        glyphs, problems = rom_fonts.all_glyphs(rom_fonts.GameMemory(bytes(rom)))
        self.assertEqual(len(problems), 1)
        self.assertIn("small: NOT REPLACED", problems[0])
        self.assertIn("large", {glyph.font for glyph in glyphs})

    def test_fit_recovers_weights_and_slant(self):
        for stem, bar, shear in ((3.4, 3.0, 0.0), (4.0, 3.4, 0.35)):
            letters = [lettering.Letter(name, gray(drawn(name, 14, 18, stem, bar, shear))) for name in "LAPSET358"]
            style = lettering.fit(letters)
            self.assertAlmostEqual(style.stem, stem, delta=0.5)
            self.assertAlmostEqual(style.bar, bar, delta=0.5)
            self.assertAlmostEqual(style.shear, shear, delta=0.06)
            self.assertTrue(all(lettering.is_drawn(letter) for letter in letters))

    def test_font_without_transparency_stays_opaque(self):
        letters = [lettering.Letter(name, gray(np.pad(drawn(name, 10, 12, 2.2, 2), 1))) for name in "LAPSET"]
        for letter in letters:
            letter.pixels[..., 3] = 255
        letters = [lettering.Letter(letter.character, letter.pixels) for letter in letters]
        result = lettering.render(letters[:1], lettering.fit(letters), letters[0].pixels.shape[1::-1], 8)
        self.assertEqual(result[..., 3].min(), 255)
        np.testing.assert_allclose(result[2, 2, :3], 0, atol=3)
        np.testing.assert_allclose(result[40, 24, :3], 255, atol=3)

    def test_undesigned_character_keeps_its_own_shape(self):
        shape = np.zeros((12, 12))
        shape[2:10, 2:10] = np.eye(8)
        letters = [lettering.Letter("A", gray(drawn("A", 10, 10, 2, 2))), lettering.Letter("\u2020", gray(shape))]
        style = lettering.fit(letters)
        self.assertFalse(lettering.is_drawn(letters[1]))
        result = lettering.render(letters[1:], style, (12, 12), 8)[..., 3]
        self.assertGreater(result[48, 48], 200)
        self.assertEqual(result[16, 80], 0)

    def test_picture_label_replaces_text_and_keeps_the_background(self):
        word = np.concatenate([drawn(name, 9, 11, 2, 2) for name in "LAP"], axis=1)
        backdrop = np.full(word.shape + (4,), (20, 60, 90, 255), dtype=np.float32)
        ink = np.array((250, 240, 200, 255), dtype=np.float32)
        picture = lettering.to_bytes(backdrop * (1 - word[..., None]) + ink * word[..., None])
        halves = {1: picture[:, :16], 2: picture[:, 16:]}
        label = baked.Label("LAP", [[1, 2]])
        result = baked.redraw(label, halves, 8)
        self.assertEqual(result[1].shape, (13 * 8, 16 * 8, 4))
        joined = np.concatenate([result[1], result[2]], axis=1)
        self.assertTrue(all(lettering.is_drawn(letter) for letter in label.letters))
        np.testing.assert_allclose(joined[2, 2], (20, 60, 90, 255), atol=2)
        np.testing.assert_allclose(joined[6 * 8, 2 * 8], ink, atol=6)

    def test_unknown_picture_hash_is_an_error(self):
        with self.assertRaises(baked.LabelError):
            baked.redraw(baked.Label("LAP", [[1]]), {}, 8)

    def test_dds_layout(self):
        pixels = np.full((6, 10, 4), 200, dtype=np.uint8)
        data = pack.encode_dds(pixels)
        self.assertEqual(data[:4], b"DDS ")
        self.assertEqual(struct.unpack_from("<II", data, 12), (6, 10))
        self.assertEqual(struct.unpack_from("<I", data, 28)[0], 4)
        self.assertEqual(len(data), 148 + 4 * (60 + 15 + 2 + 1))

    def test_build_and_survey_commands(self):
        for name, value in (("FONTS", {"large": 0x8008BEBC}), ("FONT_SEARCH", (0, 0)), ("pak_glyphs", lambda _: [])):
            patcher = mock.patch.object(rom_fonts, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as output:
            root = Path(folder)
            rom, out, dump = root / "game.z64", root / "text.rtz", root / "dump"
            rom.write_bytes(self.rom)
            dump.mkdir()
            blank = np.zeros((8, 8, 4), np.uint8)
            scene = [scenery.Texture("course_sign", 0x80330800, blank, {1, 2}),
                     scenery.Texture("course_wall", 0x80330900, blank + 255, {3})]
            coverage = drawn("8", 13, 13, 3, 3)[:, :15]
            tmem = np.pad(np.round(coverage * 255).astype(np.uint8), ((0, 0), (0, 1)))
            tmem[1::2] = tmem[1::2].reshape(-1, 2, 2, 4)[:, :, ::-1].reshape(-1, 16)
            tile = rdp.Tile(4, 1, 2, 15, 15)
            data = tmem.tobytes().ljust(rdp.TMEM_SIZE, b"\0")
            digest = f"{rdp.hash_tile(data, tile):016x}"
            (dump / f"{digest}.v5.tmem").write_bytes(data)
            (dump / f"{digest}.v5.tile.json").write_text(json.dumps(
                {"tile": {"fmt": 4, "siz": 1, "line": 2, "tmem": 0, "palette": 0}, "width": 15, "height": 15,
                 "tlut": "None"}))
            with (mock.patch.object(rom_fonts, "USA_XXH3", rom_fonts.xxhash.xxh3_64_intdigest(self.rom)),
                  mock.patch.object(pictures, "read_catalogue", return_value=[]),
                  mock.patch.object(scenery, "all_textures", side_effect=lambda memory: iter(scene)),
                  mock.patch.dict(scenery.SIGNS, {"course_sign": (0x80330800,)})):
                self.assertEqual(command.main(["survey", "--rom", str(rom), "--dump", str(dump), "--out",
                                               str(root / "survey")]), 0)
                labels = root / "survey" / "labels.json"
                contents = json.loads(labels.read_text())
                self.assertEqual(contents["pictures"], {digest: ""})
                contents["pictures"][digest] = "8"
                labels.write_text(json.dumps(contents))
                self.assertEqual(command.main(["build", "--rom", str(rom), "--dump", str(dump), "--labels",
                                               str(labels), "--out", str(out)]), 0)
                self.assertEqual(command.main(["build", "--full", "--rom", str(rom), "--out", str(root / "all.rtz"),
                                               "--jobs", "1"]), 0)
            with zipfile.ZipFile(root / "all.rtz") as archive:
                self.assertEqual(json.loads(archive.read("mod.json"))["id"], "aerogauge_hd")
                everything = {entry["hashes"]["rt64"] for entry in json.loads(archive.read("rt64.json"))["textures"]}
            with zipfile.ZipFile(out) as archive:
                database = json.loads(archive.read("rt64.json"))
                self.assertEqual(json.loads(archive.read("mod.json"))["game_id"], "aerogauge")
                names = set(archive.namelist())
            self.assertEqual({entry["path"] for entry in database["textures"]} | {"mod.json", "rt64.json"}, names)
            shared = {entry["path"] for entry in database["textures"] if int(entry["hashes"]["rt64"], 16) in (1, 2)}
            self.assertEqual(len(shared), 1)
            self.assertIn(digest, {entry["hashes"]["rt64"] for entry in database["textures"]})
            memory = rom_fonts.GameMemory(self.rom)
            shown = {glyph.hash for glyph in rom_fonts.all_glyphs(memory)[0] if not lettering.is_blank(glyph.pixels)}
            self.assertEqual(len(database["textures"]), len(shown) + 3)
            self.assertEqual(everything, {f"{value:016x}" for value in shown | {1, 2, 3}})
            self.assertEqual(database["operationFilters"], [{"wildcard": "fonts/*", "operation": "preload"}])
            self.assertTrue((root / "preview" / "font_large.png").exists())
        self.assertIn("large: 38 characters", output.getvalue())

    def test_catalogue_reads_and_names_each_picture_once(self):
        catalogue = pictures.read_catalogue()
        self.assertEqual(len({(picture.name, getattr(picture, "palette", 0)) for picture in catalogue}), len(catalogue))
        self.assertTrue(all(bool(picture.wording) == (picture.kind == "type") for picture in catalogue))

    def test_wording_marks(self):
        words = pictures.read_wording("LAP/nTIME {1,2,30,20}{#ff0000}{on clear}{slanted}{weight 2.5}")
        self.assertEqual((words.text, words.box, words.slanted, words.weight), ("LAP\nTIME", (1, 2, 30, 20), True, 2.5))
        self.assertEqual((words.ink.tolist(), words.ground.tolist()), ([1, 0, 0, 1], [0, 0, 0, 0]))

    def test_menu_picture_is_cut_into_the_tiles_the_game_loads(self):
        rom = bytearray(self.rom)
        address, palette = 0x80275000, 0x80276000
        indices = np.arange(24 * 10, dtype=np.uint8).reshape(10, 24)
        write(rom, address, indices.tobytes())
        write(rom, palette, struct.pack(">256H", *range(1, 1024, 4)))
        memory = rom_fonts.GameMemory(bytes(rom))
        picture = pictures.Picture(address, palette, "CI", 8, 24, 10, [(16, 5)])
        whole = pictures.source_pixels(memory, picture)
        parts = list(pictures.pieces(memory, picture, whole, 1))
        self.assertEqual(len(parts), 5)
        np.testing.assert_array_equal(parts[4][1], whole)
        np.testing.assert_array_equal(parts[0][1], whole[:5, :16])
        np.testing.assert_array_equal(parts[1][1][:, :8], whole[:5, 16:])
        np.testing.assert_array_equal(parts[1][1][:4, 8:], whole[1:5, :8])

    def test_wording_is_set_again_in_place(self):
        word = np.concatenate([drawn(name, 12, 14, 2.4, 2.4) for name in "LAPTE"], axis=1)
        word = np.pad(word, ((2, 2), (2, 2)))
        source = gray(word)
        source[..., 3] = 255
        picture = pictures.Picture(0, 0, "IA", 8, *word.shape[::-1], [], "type", [pictures.Wording("LAPTE")])
        result, likeness, problems = pictures.redraw(picture, source, 4)
        self.assertEqual(problems, [])
        self.assertGreater(min(likeness), 0.75)
        height, width = word.shape
        small = result.reshape(height, 4, width, 4, 4).mean(axis=(1, 3))[..., 0] / 255
        self.assertLess(np.abs(small - word).mean(), 0.06)

    def test_wording_that_does_not_match_is_reported_and_traced(self):
        source = np.full((16, 60, 4), 255, np.uint8)
        source[..., :3] = np.random.default_rng(1).integers(0, 2, (16, 60, 1)) * 255
        picture = pictures.Picture(0, 0, "IA", 8, 60, 16, [], "type", [pictures.Wording("GAUGE")])
        result, _, problems = pictures.redraw(picture, source, 4)
        self.assertEqual(result.shape, (64, 240, 4))
        self.assertIn("traced from the original", problems[0])

    def test_enlarged_artwork_keeps_its_colors_and_tiles_seamlessly(self):
        rng = np.random.default_rng(3)
        source = np.dstack([rng.integers(0, 256, (12, 12, 3)), np.full((12, 12), 255)]).astype(np.uint8)
        for enlarge in (artwork.enlarge, upscaler.Upscaler()):
            result = enlarge(source, 4, (True, True))
            self.assertEqual(result.shape, (48, 48, 4))
            shifted = enlarge(np.roll(source, (5, 7), (0, 1)), 4, (True, True))
            np.testing.assert_allclose(shifted, np.roll(result, (20, 28), (0, 1)).astype(int), atol=3)
        middle = source[..., :3].mean(axis=(0, 1))
        np.testing.assert_allclose(result[..., :3].mean(axis=(0, 1)), middle, atol=8)

    def test_model_output_keeps_the_original_shades(self):
        source = np.full((8, 8, 4), 255, np.uint8)
        source[:, 4:, :3] = (200, 40, 10)
        enlarge = upscaler.Upscaler(model=("unused", "unused"))
        enlarge.network = lambda color: np.repeat(np.repeat(color * 0.6, 4, axis=0), 4, axis=1)
        result = enlarge(source, 4)
        np.testing.assert_allclose(result[2:30, 24:, :3].mean(axis=(0, 1)), (200, 40, 10), atol=6)
        self.assertEqual(result[..., 3].min(), 255)

    def test_menu_picture_is_hashed_in_tiles_and_whole(self):
        memory = mock.Mock(bytes=lambda address, size: bytes(index * 7 & 255 for index in range(size)))
        shapes = {}
        for width, height, tile in ((144, 14, (140, 14)), (128, 115, (64, 115)), (16, 8, (16, 8))):
            picture = pictures.Picture(0x80300000, 0, "I", 4, width, height, [tile])
            shapes[width] = [found[3:] for found in pictures.tile_hashes(memory, picture)]
        self.assertEqual(shapes[144], [(140, 14), (140, 14), (144, 14)])
        self.assertEqual(shapes[128], [(64, 115), (64, 115)])
        self.assertEqual(shapes[16], [(16, 8)])

    def test_only_solid_lettering_gets_a_redrawn_shadow(self):
        scale, cover = 4, np.zeros((12, 20))
        cover[3:9, 5:9] = cover[3:9, 11:15] = 1
        face = np.kron(cover, np.ones((scale, scale)))
        region = np.zeros((12, 20, 4))
        region[4:10, 6:10] = region[4:10, 12:16] = 0, 0, 0, 255
        region[cover > 0] = 200, 200, 200, 255
        shadow = pictures.draw_shadow(region, cover, face, scale)
        self.assertGreater(shadow[9 * scale + 1, 7 * scale, 3], 0)
        self.assertEqual(shadow[0, 0, 3], 0)
        button = np.full((12, 20, 4), 255.0)
        button[cover > 0] = 0
        self.assertIsNone(pictures.draw_shadow(button, cover, face, scale))

    def test_bar_runs_on_behind_its_lettering(self):
        scale = 4
        strip = np.zeros((8 * scale, 2 * scale, 4), np.float32)
        strip[..., :3], strip[..., 3] = np.linspace(200, 40, 8 * scale)[:, None, None], 255
        face = np.zeros((8 * scale, 20 * scale), np.float32)
        face[8:24, 32:48] = 1
        bar = artwork.unpremultiply(pictures.draw_bar(strip, face, scale))
        np.testing.assert_allclose(bar[:, 0, 0], strip[:, 0, 0], atol=1)
        self.assertLess(bar[16, 31, 0], 0.5 * strip[16, 0, 0])

    def test_covered_part_leaves_no_trace_outside(self):
        source = np.zeros((12, 12, 4), np.uint8)
        source[..., 3] = 255
        clean = artwork.enlarge(source, 4)
        source[4:8, 4:8, :3] = 255
        cover = np.zeros((4, 4, 4), np.uint8)
        cover[..., 3] = 255
        drawn = pictures.enlarge_under(source, cover, 4, 4, 4, artwork.enlarge)
        outside = np.ones(drawn.shape[:2], bool)
        outside[16:32, 16:32] = False
        np.testing.assert_array_equal(drawn[outside], clean[outside])
        self.assertGreater(drawn[24, 24, 0], 200)

    def test_sky_keeps_its_haze_and_its_edges(self):
        source = np.full((16, 16, 4), 120, np.uint8)
        detail = np.full((64, 64, 4), 220, np.uint8)
        result = upscaler.soften(detail, source, 4)
        self.assertEqual((result[0, 0, 0], result[32, 32, 0]), (120, 155))

    def test_missing_model_is_an_error(self):
        with tempfile.TemporaryDirectory() as folder, self.assertRaises(upscaler.ModelError):
            upscaler.find_model(folder)

    def test_display_lists_yield_the_textures_they_draw(self):
        rom = bytearray(self.rom)
        image, commands = 0x80278000, 0x80279000
        write(rom, image, bytes(range(256)) * 8)
        write(rom, commands, struct.pack(
            ">16I", 0xFD700000, image, 0xF5700000, 0x07080200, 0xF3000000, 0x073FF100,
            0xF5681000, 0x00098250, 0xF2000000, 0x0007C07C, 0xB1000000, 0, 0xB8000000, 0, 0, 0))
        memory = rom_fonts.GameMemory(bytes(rom))
        found = list(scenery.Reader(memory, commands, 64).draws())
        self.assertEqual(len(found), 1)
        self.assertEqual((found[0].address, found[0].tile.width, found[0].tile.height), (image, 32, 32))

    def test_wrong_rom_is_refused(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stderr(io.StringIO()) as errors:
            path = Path(folder) / "game.z64"
            path.write_bytes(self.rom)
            self.assertEqual(command.main(["build", "--rom", str(path)]), 1)
        self.assertIn("is not AeroGauge (USA)", errors.getvalue())


RT64_HASHES = (
    ((4, 0, 1, 10, 14), "53e5ac782454d942"),
    ((3, 0, 2, 13, 16), "ad0a213a20e1a709"),
    ((3, 1, 4, 29, 20), "15edc5e354b9cd99"),
    ((4, 1, 3, 17, 9), "e9a11607ed60f532"),
    ((0, 2, 5, 18, 7), "3b381b0d17d705aa"),
    ((0, 3, 3, 11, 5), "050a252b28934746"),
    ((2, 0, 1, 10, 14, 32768), "3fd1d15ca69c1eb3"),
    ((2, 1, 2, 15, 20, 32768, 3), "b2ded9d7c5a28bef"),
    ((2, 0, 1, 16, 16, 49152, 0, 5), "e3300900186e167e"),
)

if __name__ == "__main__":
    unittest.main()
