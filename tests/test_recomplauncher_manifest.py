"""Launcher manifest regression checks for the fields launchers depend on."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
DUMPS = {
    "USA (.z64)": "198b9e0e",
    "USA (.v64 byte order)": "04038cb8",
    "USA (.n64 byte order)": "1b3db347",
    "Japan Rev A (.z64)": "f322b641",
    "Japan Rev A (.v64 byte order)": "1a5f6c19",
}


def load_manifest():
    return json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


class RecompLauncherManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = load_manifest()

    def test_identity_and_programs(self):
        self.assertEqual(1, self.manifest["format"])
        self.assertNotIn("game", self.manifest)
        self.assertEqual("alondero/aerogauge-recomp", self.manifest["repo"])
        self.assertEqual(["aerogauge_modern.exe", "aerogauge_modern"], self.manifest["start"]["program"])
        self.assertEqual(["--rom", "{input:game}", "--data", "{data}", "--no-update-check"],
                         self.manifest["start"]["args"])

    @unittest.skipUnless(shutil.which("g++"), "g++ needed to run the port's argument parser")
    def test_port_understands_the_launch_arguments(self):
        values = {"{input:game}": "my game.v64", "{data}": "launcher data"}
        arguments = [values.get(argument, argument) for argument in self.manifest["start"]["args"]]
        with tempfile.TemporaryDirectory(prefix="aero-manifest-") as temporary:
            cpp = Path(temporary) / "parse.cpp"
            cpp.write_text("""
#include <cstdio>
#include "aero_cli.h"
int main(int argc, char** argv) {
    const auto options = aero::cli::parse(argc, argv);
    std::printf("%s|%s|%d|%s", options.rom_path.value_or("").c_str(), options.data_path.value_or("").c_str(),
                options.no_update_check, options.error.c_str());
}
""", encoding="utf-8")
            exe = cpp.with_suffix(".exe")
            subprocess.run(["g++", "-std=c++17", "-I", str(ROOT / "src"), str(cpp), "-o", str(exe)], check=True)
            parsed = subprocess.run([str(exe), *arguments], capture_output=True, text=True, check=True).stdout
        self.assertEqual("my game.v64|launcher data|1|", parsed)

    def test_game_input_has_n64_ids_and_verified_dumps(self):
        game, = self.manifest["inputs"]
        self.assertEqual(("game", "game"), (game["id"], game["role"]))
        self.assertEqual(["z64", "n64", "v64"], game["formats"][0]["extensions"])
        self.assertEqual({"NAGE", "NAGJ"}, set(game["check"]["ids"]))
        self.assertEqual(DUMPS, {dump["name"]: dump["crc32"] for dump in game["dumps"]})
        self.assertEqual({8388608}, {dump["size"] for dump in game["dumps"]})

    def test_listed_dumps_match_the_supported_roms(self):
        roms = {"USA": ROOT / "AeroGauge (USA).z64", "Japan Rev A": ROOT / "AeroGauge (Japan) (Rev A).z64"}
        if not all(path.is_file() for path in roms.values()):
            self.skipTest("both ROMs needed to verify the listed checksums")
        for name, expected in DUMPS.items():
            region, order = name.split(" (")
            data = bytearray(roms[region].read_bytes())
            width = {".z64)": 1, ".v64 byte order)": 2, ".n64 byte order)": 4}[order]
            swapped = bytearray(len(data))
            for offset in range(width):
                swapped[offset::width] = data[width - 1 - offset::width]
            with self.subTest(dump=name):
                self.assertEqual(expected, f"{zlib.crc32(swapped):08x}")

    def test_desktop_release_packaging_includes_manifest(self):
        workflow = (ROOT / ".github" / "workflows" / "build-release.yml").read_text(encoding="utf-8")
        self.assertIn("aerogauge.jp.syms.toml recomplauncher.json dist/", workflow)
        self.assertIn("'recomplauncher.json'", workflow)

    def test_everything_launcher_managed_stays_under_data(self):
        for entry in self.manifest["config"]:
            self.assertEqual("json", entry["format"])
            for place in entry["file"]:
                self.assertTrue(place["path"].startswith("{data}/"), place)
        self.assertEqual([
            "{data}/saves",
            "{data}/graphics.json",
            "{data}/enhancements.json",
            "{data}/controls.json",
            "{data}/mods.json",
            "{data}/mod_config",
        ], self.manifest["saves"])

    def test_json_values_are_json_tokens(self):
        def check_values(values, where):
            for key, value in values.items():
                with self.subTest(where=where, key=key):
                    json.loads(value)

        for entry in self.manifest["config"]:
            check_values(entry.get("new", {}), f'{entry["id"]}.new')
        for setting in self.manifest.get("settings", []):
            check_values(setting.get("defaults", {}), f'{setting["id"]}.defaults')
            for choice in setting.get("choices", []):
                check_values(choice.get("set", {}), f'{setting["id"]}.{choice["label"]}')

    def test_settings_reference_declared_configs(self):
        config_ids = {entry["id"] for entry in self.manifest["config"]}
        for setting in self.manifest.get("settings", []):
            target = setting.get("in", "main")
            self.assertIn(target, config_ids | {"args"})
            self.assertTrue(setting.get("choices") or setting.get("slider"), setting["id"])


if __name__ == "__main__":
    unittest.main()
