"""Decompilation registry, measurement, and generated-report checks."""
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib
import unittest

from scripts.gen_syms_toml import region_replacements
from tools.build_decompilation_progress import (
    ROOT,
    ReportError,
    build_report,
    load_definition,
)

CONFIG = ROOT / "decompilation.toml"
REPORT = ROOT / "docs" / "decompilation-progress" / "index.html"

class RegistryTests(unittest.TestCase):
    def test_registry_is_valid_and_every_replacement_has_its_files(self):
        definition = load_definition(CONFIG)
        self.assertEqual(definition["schema_version"], 1)
        self.assertTrue(definition["replacement"])
        for entry in definition["replacement"]:
            with self.subTest(symbol=entry["symbol"]):
                self.assertTrue((ROOT / entry["source"]).is_file())
                self.assertTrue((ROOT / entry["documentation"]).is_file())
                self.assertIn(entry["status"], {"behavioral", "matching", "runtime"})

    def test_both_regions_dispatch_every_replacement_natively_without_hooks(self):
        documented = {entry["symbol"] for entry in load_definition(CONFIG)["replacement"]
                      if entry["status"] != "runtime"}
        self.assertEqual(documented, set(region_replacements(False).values()))
        for name, japanese in (("aerogauge.us.toml", False), ("aerogauge.jp.toml", True)):
            with self.subTest(config=name):
                registered = sorted(region_replacements(japanese).values())
                patches = tomllib.loads((ROOT / name).read_text(encoding="utf-8"))["patches"]
                self.assertNotIn("hook", patches)
                self.assertNotIn("instruction", patches)
                self.assertEqual(len(patches["ignored"]), len(set(patches["ignored"])))
                self.assertEqual(len(patches["stubs"]), len(set(patches["stubs"])))
                self.assertEqual(patches["aero_native_replacements"], registered)
                self.assertLessEqual(set(registered), set(patches["ignored"]))
                self.assertTrue(set(registered).isdisjoint(patches["stubs"]))

    def test_runtime_entries_are_not_dispatched_and_assembly_stays_untranslated(self):
        definition = load_definition(CONFIG)
        runtime = {entry["symbol"] for entry in definition["replacement"] if entry["status"] == "runtime"}
        assembly = {entry["symbol"] for entry in definition["assembly"]}
        patches = tomllib.loads((ROOT / "aerogauge.us.toml").read_text(encoding="utf-8"))["patches"]
        self.assertTrue(runtime.isdisjoint(region_replacements(False).values()))
        self.assertLessEqual(set(patches["stubs"]), assembly)
        self.assertTrue(assembly.isdisjoint(region_replacements(False).values()))
        for entry in definition["replacement"]:
            if entry["status"] == "runtime":
                with self.subTest(symbol=entry["symbol"]):
                    source = (ROOT / entry["source"]).read_text(encoding="utf-8")
                    self.assertIn(f'void sdk_{entry["symbol"]}(', source)

    def test_invalid_status_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "bad.toml"
            path.write_text(
                CONFIG.read_text(encoding="utf-8").replace(
                    'status = "behavioral"', 'status = "partial"', 1
                ),
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ReportError, "status must be one of"):
                load_definition(path)


class ReportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report, cls.output, cls.documentation, cls.root = build_report(CONFIG)

    def test_memory_and_weight_cover_unique_code_without_double_counting(self):
        totals = self.report["totals"]
        memory_total = sum(segment["size"] for segment in self.report["memory"])
        self.assertEqual(memory_total, totals["sectionBytes"])
        self.assertAlmostEqual(
            sum(function["weight"] for function in self.report["functions"]),
            totals["uniqueCodeBytes"],
            places=2,
        )
        state_sizes = {}
        for segment in self.report["memory"]:
            state_sizes[segment["state"]] = state_sizes.get(segment["state"], 0) + segment["size"]
        self.assertEqual(state_sizes["source"] + state_sizes["runtime"], totals["sourceBytes"])
        self.assertEqual(totals["recoverableBytes"] + totals["assemblyBytes"], totals["uniqueCodeBytes"])
        self.assertEqual(totals["sourceFunctions"], totals["recoverableFunctions"])
        self.assertNotIn("mixed-source", state_sizes)

    def test_multiple_sections_and_absorbed_fragments_are_supported(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "docs").mkdir()
            (root / "docs" / "decompilation.md").write_text("# fixture\n", encoding="utf-8")
            (root / "symbols.toml").write_text(
                """[[section]]
name = ".text"
rom = 0x1000
vram = 0x80000400
size = 0x100
functions = [
    { name = "one", vram = 0x80000400, size = 0x40 },
    { name = "one_tail", vram = 0x80000420, size = 0x20 },
]

[[section]]
name = ".overlay"
rom = 0x2000
vram = 0x80000400
size = 0x100
functions = [
    { name = "two", vram = 0x80000400, size = 0x40 },
]
""",
                encoding="utf-8",
            )
            (root / "recompile.toml").write_text("[patches]\nstubs = []\nignored = []\n", encoding="utf-8")
            (root / "decompilation.toml").write_text(
                """schema_version = 1
[project]
name = "Fixture"
target = "Fixture target"
method = "Fixture method"
symbols = "symbols.toml"
recompile_config = "recompile.toml"
documentation = "docs/decompilation.md"
[report]
output = "docs/progress/index.html"
title = "Fixture progress"
[[replacement]]
symbol = "one"
label = "One"
unit = "fixture"
status = "behavioral"
source = "one.c"
documentation = "docs/decompilation.md"
verification = "fixture oracle"
absorbs = ["one_tail"]

[[replacement]]
symbol = "two"
label = "Two"
unit = "fixture"
status = "behavioral"
source = "two.c"
documentation = "docs/decompilation.md"
verification = "fixture oracle"
""",
                encoding="utf-8",
            )
            (root / "one.c").write_text("void one(void) {}\n", encoding="utf-8")
            (root / "two.c").write_text("void two(void) {}\n", encoding="utf-8")
            report, output, documentation, project_root = build_report(root / "decompilation.toml")
            self.assertEqual(len(report["sections"]), 2)
            self.assertEqual(report["totals"]["absorbedFunctions"], 1)
            self.assertEqual(report["totals"]["functions"], 2)
            self.assertEqual(report["totals"]["sourceBytes"], 0x80)
            self.assertEqual(report["totals"]["uniqueCodeBytes"], 0x80)
            self.assertEqual(output, (root / "docs" / "progress" / "index.html").resolve())
            self.assertEqual(project_root, root.resolve())

            bad = root / "bad.toml"
            bad.write_text(
                (root / "decompilation.toml").read_text(encoding="utf-8").replace(
                    'source = "one.c"', 'source = "missing.c"', 1
                ),
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ReportError, "replacement source does not exist"):
                build_report(bad)

            outside = root / "outside.toml"
            outside.write_text(
                (root / "decompilation.toml").read_text(encoding="utf-8").replace(
                    'symbols = "symbols.toml"', 'symbols = "../symbols.toml"', 1
                ),
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ReportError, "escapes the decompilation project"):
                build_report(outside)

            (root / "duplicate-symbols.toml").write_text(
                (root / "symbols.toml").read_text(encoding="utf-8").replace(
                    'name = ".overlay"', 'name = ".text"', 1
                ),
                encoding="utf-8",
            )
            duplicate = root / "duplicate.toml"
            duplicate.write_text(
                (root / "decompilation.toml").read_text(encoding="utf-8").replace(
                    'symbols = "symbols.toml"', 'symbols = "duplicate-symbols.toml"', 1
                ),
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ReportError, "duplicate section name"):
                build_report(duplicate)

    def test_generated_report_is_current_and_self_contained(self):
        result = subprocess.run(
            [sys.executable, "-B", "tools/build_decompilation_progress.py", "--check"],
            cwd=ROOT,
            text=True,
            capture_output=True,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        html = REPORT.read_text(encoding="utf-8")
        self.assertIn("const REPORT = ", html)
        self.assertNotIn("<script src=", html)
        self.assertNotIn('<link rel="stylesheet"', html)
        self.assertIn("Input digest ", html)


if __name__ == "__main__":
    unittest.main()
