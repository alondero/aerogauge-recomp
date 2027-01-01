"""Release publication rules, the dry-run version, and the packaged Android asset layout."""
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


PUBLISH = "if: ${{ (inputs.publish == true || inputs.publish == 'true') }}"
DRY_RUN = "if: ${{ !(inputs.publish == true || inputs.publish == 'true') }}"
SIGNING = "secrets.ANDROID_KEY"


def read_workflow():
    return (ROOT / ".github/workflows/build-release.yml").read_text(encoding="utf-8")


def workflow_steps(workflow):
    """Every step as (job, name, body); names repeat between jobs."""
    steps = []
    jobs = re.split(r"^  ([A-Za-z0-9_-]+):\n", workflow[workflow.index("\njobs:\n"):], flags=re.MULTILINE)
    for job, text in zip(jobs[1::2], jobs[2::2]):
        for body in re.split(r"^      - ", text, flags=re.MULTILINE)[1:]:
            name = re.search(r"^(?:        )?name: (.+)$", body, re.MULTILINE)
            steps.append((job, name.group(1) if name else body.splitlines()[0], body))
    return steps


class WorkflowStepTests(unittest.TestCase):
    def test_every_step_is_parsed_once_with_its_job(self):
        workflow = read_workflow()
        steps = workflow_steps(workflow)
        self.assertEqual(len(steps), len(re.findall(r"^      - ", workflow, re.MULTILINE)))
        self.assertEqual(len({(job, name) for job, name, _ in steps}), len(steps))
        self.assertGreater(len(steps), len({name for _, name, _ in steps}))


class PublishWorkflowTests(unittest.TestCase):
    @unittest.skipUnless(os.name == "posix" and shutil.which("bash"), "POSIX bash needed to run the workflow step")
    def test_publication_without_a_tag_stops_the_release(self):
        step, = [body for _, name, body in workflow_steps(read_workflow())
                 if name == "Require a tag for publication"]
        script = textwrap.dedent(step.split("run: |\n", 1)[1])
        for publish, tag, allowed in (("true", "", False), ("true", "v1.2.3", True),
                                      ("false", "", True), ("false", "v1.2.3", True)):
            with self.subTest(publish=publish, tag=tag):
                result = subprocess.run(["bash", "-e", "-c", script], capture_output=True, text=True,
                                        env={**os.environ, "PUBLISH": publish, "RELEASE_TAG": tag})
                self.assertEqual(result.returncode == 0, allowed, result.stdout + result.stderr)

    @unittest.skipUnless(os.name == "posix" and shutil.which("bash"), "POSIX bash needed to run the workflow step")
    def test_texture_packs_are_checked_before_release(self):
        step, = [body for _, name, body in workflow_steps(read_workflow()) if name == "Fetch HD texture packs"]
        script = textwrap.dedent(step.split("run: |\n", 1)[1])
        fake_gh = textwrap.dedent("""\
            #!/usr/bin/env bash
            echo "$*" >> "$CALLS"
            case "$2" in
              view) [ "$CASE" != unpublished ] && echo v0.2.0 ;;
              download)
                mkdir packs && cd packs
                echo full > aerogauge-rt64-hd.rtz
                echo text > aerogauge-rt64-hd-text.rtz
                sha256sum aerogauge-rt64-hd.rtz aerogauge-rt64-hd-text.rtz | sed 's/$/\\r/' > SHA256SUMS
                if [ "$CASE" = damaged ]; then echo x >> aerogauge-rt64-hd-text.rtz; fi
                if [ "$CASE" = unlisted ]; then sed -i 1d SHA256SUMS; fi ;;
            esac
            """)
        for case, tag, allowed in (("latest", "", True), ("chosen", "v0.2.0", True), ("unpublished", "", False),
                                   ("damaged", "", False), ("unlisted", "", False)):
            with self.subTest(case=case), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                (root / "gh").write_text(fake_gh)
                (root / "gh").chmod(0o755)
                result = subprocess.run(["bash", "-e", "-c", script], capture_output=True, text=True, cwd=root,
                                        env={**os.environ, "PATH": f"{root}:{os.environ['PATH']}", "CASE": case,
                                             "CALLS": str(root / "calls"), "GITHUB_OUTPUT": str(root / "output"),
                                             "TEXTURES_REPO": "owner/textures", "TEXTURE_PACK_TAG": tag})
                self.assertEqual(result.returncode == 0, allowed, result.stdout + result.stderr)
                self.assertTrue((root / "calls").read_text().startswith(
                    f"release view {tag + ' ' if tag else ''}--repo owner/textures "))
                if allowed:
                    self.assertEqual((root / "output").read_text(), "tag=v0.2.0\n")

    def test_release_signing_secrets_are_publish_only(self):
        workflow = read_workflow()
        signing = [step for step in workflow_steps(workflow) if SIGNING in step[2]]
        self.assertTrue(signing)
        self.assertEqual(sum(body.count(SIGNING) for _, _, body in signing), workflow.count(SIGNING),
                         "signing secrets must not be exposed outside a step")
        for job, name, body in signing:
            with self.subTest(job=job, step=name):
                self.assertIn(PUBLISH, body)

    def test_only_publication_builds_a_release_signed_apk(self):
        builds = {True: 0, False: 0}
        for job, name, body in workflow_steps(read_workflow()):
            for command in re.findall(r"build_android\.py(.*)", body):
                release = "--release" in command
                builds[release] += 1
                with self.subTest(job=job, step=name):
                    self.assertIn(PUBLISH if release else DRY_RUN, body)
        self.assertEqual(builds, {True: 1, False: 1})


class DryRunVersionTests(unittest.TestCase):
    def test_gradle_accepts_the_dry_run_version_with_a_positive_code(self):
        gradle = (ROOT / "android/app/build.gradle").read_text(encoding="utf-8")
        pattern = re.search(r"releaseVersion =~ /(.+)/$", gradle, re.MULTILINE).group(1)
        code = re.search(r"^\s*versionCode (.+)$", gradle, re.MULTILINE).group(1)
        self.assertRegex(code, r"^[\sparts\[\]0-9*+]+$")
        formats = re.findall(r"AERO_VERSION: .*\|\| format\('([^']+)', github\.sha\)", read_workflow())
        self.assertEqual(len(formats), 5)
        for template in formats:
            version = template.format("a" * 40)
            with self.subTest(version=version):
                match = re.fullmatch(pattern, version)
                self.assertIsNotNone(match, "Gradle rejects the dry-run version")
                parts = [int(part) for part in match.groups()]
                self.assertGreater(eval(code, {"__builtins__": {}}, {"parts": parts}), 0)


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


class AndroidPortabilityTests(unittest.TestCase):
    def test_texture_pack_download_avoids_std_stop_token(self):
        for path in ("src/aero_texture_pack.h", "src/aero_texture_pack.cpp"):
            with self.subTest(path=path):
                text = (ROOT / path).read_text(encoding="utf-8")
                self.assertNotIn("stop_token", text)


if __name__ == "__main__":
    unittest.main()
