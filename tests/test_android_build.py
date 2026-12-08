"""Android dry-run versions must remain valid Gradle inputs."""
import re
from pathlib import Path
import unittest
import tempfile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts import build_android as android

ROOT = Path(__file__).resolve().parents[1]


class DryRunVersionTests(unittest.TestCase):
    def test_workflow_dry_run_has_positive_android_version_code(self):
        workflow = (ROOT / ".github/workflows/build-release.yml").read_text(encoding="utf-8")
        # Read the workflow input to Gradle; the Android SDK is not needed here.
        match = re.search(r"format\('([^']*-dryrun-\{0\})', github\.sha\)", workflow)
        self.assertIsNotNone(match, "Android dry-run version must identify the dispatched commit")
        version = match.group(1).format("a" * 40)
        parts = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)(?:[-+].*)?", version)
        self.assertIsNotNone(parts, "Dry-run version must satisfy Gradle's semantic version parser")
        major, minor, patch = map(int, parts.groups())
        # Mirrors android/app/build.gradle; Android requires a positive code.
        version_code = major * 1_000_000 + minor * 1_000 + patch
        self.assertGreater(version_code, 0, f"Invalid Android versionCode for {version}")


def workflow_step(workflow: str, name: str) -> str:
    match = re.search(
        rf"^      - name: {re.escape(name)}\n(?P<body>.*?)(?=^      - name: |^  [A-Za-z0-9_-]+:|\Z)",
        workflow,
        re.MULTILINE | re.DOTALL,
    )
    if match is None:
        raise AssertionError(f"workflow step not found: {name}")
    return match.group("body")


class PublishWorkflowTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.workflow = (ROOT / ".github/workflows/build-release.yml").read_text(encoding="utf-8")

    def test_publish_requires_an_explicit_tag(self):
        step = workflow_step(self.workflow, "Require a tag for publication")
        self.assertIn('if [ "$PUBLISH" = true ] && [ -z "$RELEASE_TAG" ]; then', step)
        self.assertIn("A release tag is required when publish is true", step)

    def test_release_signing_and_build_are_publish_only(self):
        publish = "if: ${{ (inputs.publish == true || inputs.publish == 'true') }}"
        for name in ("Check Android signing configuration", "Build release-signed APK"):
            with self.subTest(name=name):
                self.assertIn(publish, workflow_step(self.workflow, name))

    def test_dry_run_uses_debug_signing_without_release_credentials(self):
        dry_run = "if: ${{ !(inputs.publish == true || inputs.publish == 'true') }}"
        step = workflow_step(self.workflow, "Build debug APK for dry run")
        self.assertIn(dry_run, step)
        self.assertIn("Gradle uses its disposable debug key", step)
        self.assertNotIn("ANDROID_KEYSTORE_BASE64", step)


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
