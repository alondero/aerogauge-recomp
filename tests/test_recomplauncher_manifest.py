"""Launcher manifest regression checks for the fields launchers depend on."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def load_manifest():
    return json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))


class RecompLauncherManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = load_manifest()

    def test_desktop_release_packaging_includes_manifest(self):
        workflow = (ROOT / ".github" / "workflows" / "build-release.yml").read_text(encoding="utf-8")
        self.assertIn("aerogauge.jp.syms.toml recomplauncher.json dist/", workflow)
        self.assertIn("'recomplauncher.json'", workflow)

    def test_everything_launcher_managed_stays_under_data(self):
        for entry in self.manifest["config"]:
            self.assertEqual("json", entry["format"])
            for place in entry["file"]:
                self.assertTrue(place["path"].startswith("{data}/"), place)
        for path in self.manifest["saves"]:
            self.assertTrue(path.startswith("{data}/"), path)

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
