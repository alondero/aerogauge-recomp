"""Miyoo Mini recompiler inputs: what the stock handheld build keeps, renames and drops."""
import importlib.util
from pathlib import Path
import re
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gen_miyoo_recomp", ROOT / "scripts/gen_miyoo_recomp.py")
miyoo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(miyoo)


class GeneratedInputTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.section, cls.patches = miyoo.load_inputs()
        cls.funcs, cls.stubs, cls.ignored = miyoo.plan(cls.section, cls.patches)
        cls.names = [name for name, _, _ in cls.funcs]
        cls.files = miyoo.outputs(cls.section, cls.patches, "rom.z64", 0x800000)
        cls.config = tomllib.loads(cls.files["aero.recomp.toml"])["patches"]

    def test_addresses_and_sizes_are_the_checked_in_map(self):
        self.assertEqual([(v, s) for _, v, s in self.funcs],
                         [(f["vram"], f["size"]) for f in self.section["functions"]])
        self.assertEqual(len(set(self.names)), len(self.names))

    def test_every_libultra_route_is_renamed_and_ignored(self):
        self.assertFalse([name for name in self.names if miyoo.is_libultra(name)])
        for function in self.section["functions"]:
            if miyoo.is_libultra(function["name"]):
                self.assertIn("hle_" + function["name"], self.ignored)

    def test_the_runtime_defines_exactly_the_ignored_functions(self):
        sources = "".join((ROOT / "miyoo/hh" / name).read_text(encoding="utf-8")
                          for name in ("hh_recomp.c", "hh_aero.c"))
        defined = set(re.findall(r"^void ((?:hle_|aero_pak_|aero_double_|aero_float_)\w+)\(uint8_t \*rdram", sources, re.MULTILINE))
        self.assertEqual(defined, set(self.ignored))

    def test_desktop_replacements_are_recompiled_under_plain_names(self):
        by_name = {f["name"]: f["vram"] for f in self.section["functions"]}
        replaced = set(self.patches["ignored"]) - set(miyoo.NATIVE)
        self.assertIn("guPerspectiveF", replaced)
        self.assertLessEqual(set(self.patches["aero_native_replacements"]) - set(miyoo.NATIVE), replaced)
        for name in replaced:
            self.assertNotIn(name, self.names)
            plain = f"func_{by_name[name]:08X}"
            self.assertIn(plain, self.names)
            self.assertNotIn(plain, self.ignored)
            self.assertNotIn(plain, self.stubs)

    def test_only_the_runtime_routes_keep_a_name(self):
        named = {name for name in self.names if not re.fullmatch(r"func_[0-9A-F]{8}", name)}
        self.assertEqual(named, set(self.ignored))

    def test_inconsistent_desktop_inputs_fail_generation(self):
        renamed = dict(self.patches, ignored=self.patches["ignored"] + ["no_such_function"])
        with self.assertRaisesRegex(SystemExit, "no_such_function"):
            miyoo.plan(self.section, renamed)
        stub = self.patches["stubs"][0]
        both = dict(self.patches, ignored=self.patches["ignored"] + [stub])
        with self.assertRaisesRegex(SystemExit, stub):
            miyoo.plan(self.section, both)

    def test_stubs_follow_the_desktop_config(self):
        self.assertEqual(self.config["stubs"], self.patches["stubs"])
        self.assertFalse(set(self.stubs) & set(self.ignored))

    def test_the_audio_hooks_are_the_only_patches(self):
        self.assertEqual(set(self.config), {"stubs", "ignored", "hook"})
        hooks = {hook["func"]: hook for hook in self.config["hook"]}
        self.assertEqual(set(hooks), {"func_80065240", "func_8006A3A0", "func_8006A27C"})
        for name, hook in hooks.items():
            self.assertEqual(f"func_{hook['before_vram']:08X}", name)
            self.assertIn(name, self.names)
        self.assertIn("hh_aero_sched_entry", hooks["func_80065240"]["text"])
        self.assertIn("hh_aero_take_event_entry", hooks["func_8006A3A0"]["text"])

    def test_function_table_is_sorted_and_complete(self):
        addresses = [int(a, 16) for a in re.findall(r"\{ 0x([0-9A-F]{8})u, ", self.files["aero_functable.c"])]
        self.assertEqual(len(addresses), len(self.funcs))
        self.assertEqual(addresses, sorted(addresses))

    def test_rom_identity_matches_the_published_metadata(self):
        generator = (ROOT / "scripts/gen_syms_toml.py").read_text(encoding="utf-8")
        self.assertIn(miyoo.ROM_SHA256, generator)
        metadata = (ROOT / ".recomp.json").read_text(encoding="utf-8")
        for path in ("miyoo/pack/game.json", "miyoo/tools/setup.sh", "miyoo/hh/hh_card.c"):
            for digest in set(re.findall(r"\b[0-9a-f]{40}\b", (ROOT / path).read_text(encoding="utf-8"))):
                self.assertIn(digest, metadata, path)


if __name__ == "__main__":
    unittest.main()
