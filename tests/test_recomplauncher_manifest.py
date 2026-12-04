"""Launcher manifest regression checks for the fields launchers depend on."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def load_manifest():
    return json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


class RecompLauncherManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = load_manifest()

    def test_identity_and_start_contract(self):
        manifest = self.manifest
        self.assertEqual(1, manifest["format"])
        self.assertNotIn("game", manifest)
        self.assertEqual("alondero/aerogauge-recomp", manifest["repo"])
        self.assertIn("aerogauge_modern.exe", manifest["start"]["program"])
        self.assertIn("aerogauge_modern", manifest["start"]["program"])
        self.assertEqual(
            ["--rom", "{input:game}", "--data", "{data}", "--no-update-check"],
            manifest["start"]["args"])

    def test_game_input_has_n64_ids_and_verified_dumps(self):
        inputs = self.manifest["inputs"]
        self.assertEqual(1, len(inputs))
        game = inputs[0]
        self.assertEqual("game", game["id"])
        self.assertEqual("game", game["role"])
        self.assertEqual(["z64", "n64", "v64"], game["formats"][0]["extensions"])
        self.assertEqual({"NAGE", "NAGJ"}, set(game["check"]["ids"]))
        dumps = {(dump["name"], dump["crc32"]): dump for dump in game["dumps"]}
        expected = {
            ("USA (.z64)", "198b9e0e"),
            ("USA (.v64 byte order)", "04038cb8"),
            ("USA (.n64 byte order)", "1b3db347"),
            ("Japan Rev A (.z64)", "f322b641"),
            ("Japan Rev A (.v64 byte order)", "1a5f6c19"),
        }
        self.assertEqual(expected, set(dumps))
        for dump in game["dumps"]:
            self.assertEqual(8388608, dump["size"])
            self.assertRegex(dump["crc32"], re.compile(r"^[0-9a-f]{8}$"))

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
