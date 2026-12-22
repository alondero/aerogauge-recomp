"""Release publication rules and the packaged Android asset layout."""
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import build_android as android

ROOT = Path(__file__).resolve().parents[1]


def workflow_steps():
    workflow = (ROOT / ".github/workflows/build-release.yml").read_text(encoding="utf-8")
    parts = re.split(r"^      - name: (.+)$|^  [A-Za-z0-9_-]+:$", workflow, flags=re.MULTILINE)
    return {name: body for name, body in zip(parts[1::2], parts[2::2]) if name}


class PublishWorkflowTests(unittest.TestCase):
    @unittest.skipUnless(os.name == "posix" and shutil.which("bash"), "POSIX bash needed to run the workflow step")
    def test_publication_without_a_tag_stops_the_release(self):
        step = workflow_steps()["Require a tag for publication"]
        script = textwrap.dedent(step.split("run: |\n", 1)[1])
        for publish, tag, allowed in (("true", "", False), ("true", "v1.2.3", True),
                                      ("false", "", True), ("false", "v1.2.3", True)):
            with self.subTest(publish=publish, tag=tag):
                result = subprocess.run(["bash", "-e", "-c", script], capture_output=True, text=True,
                                        env={**os.environ, "PUBLISH": publish, "RELEASE_TAG": tag})
                self.assertEqual(result.returncode == 0, allowed, result.stdout + result.stderr)

    def test_release_signing_secrets_are_publish_only(self):
        publish = "if: ${{ (inputs.publish == true || inputs.publish == 'true') }}"
        signing = {name: body for name, body in workflow_steps().items()
                   if "secrets.ANDROID_KEY" in body or "build_android.py --release" in body}
        self.assertTrue(signing)
        for name, body in signing.items():
            with self.subTest(step=name):
                self.assertIn(publish, body)


class AssetLayoutTests(unittest.TestCase):
    def test_staging_preserves_the_launcher_asset_graph_and_regions(self):
        with tempfile.TemporaryDirectory(prefix="aero-assets-") as temporary:
            root = Path(temporary)
            native = root / "native"
            for name in android.REQUIRED_RUNTIME_ASSETS:
                file = native / name
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(b"runtime asset")
            for name in ("aerogauge.syms.toml", "aerogauge.jp.syms.toml", "LICENSE", "SDL.txt"):
                (root / name).write_bytes(name.encode("ascii"))
            for japan in (False, True):
                staged = root / str(japan)
                android.stage_package_assets(staged, native, root, {"SDL.txt": root / "SDL.txt"}, japan)
                for name in android.REQUIRED_RUNTIME_ASSETS:
                    self.assertEqual((staged / "assets" / name).read_bytes(), b"runtime asset")
                self.assertTrue((staged / "aerogauge.syms.toml").is_file())
                self.assertEqual((staged / "aerogauge.jp.syms.toml").is_file(), japan)
                self.assertTrue((staged / "licenses/SDL.txt").is_file())
                self.assertFalse((staged / "assets/assets").exists())
            (native / "promptfont/promptfont.ttf").unlink()
            with self.assertRaisesRegex(RuntimeError, "Missing runtime asset"):
                android.stage_package_assets(root / "invalid", native, root, {})


if __name__ == "__main__":
    unittest.main()
