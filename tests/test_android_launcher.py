"""The Android launcher must start pickers with routed request codes and find its resources.

A picker result that is not handled is dropped without an error, leaving ROM
import, driver import, save backup, save restore or diagnostics export doing
nothing. The source checks need no JDK. PickerResults.java and TouchMode.java
have no Android dependency; tests/android/PickerResultsTest.java and
tests/android/TouchModeTest.java run them on a host JVM and are skipped without one.
"""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.patched_source import method

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "android/app/src/main"
JAVA = APP / "java/io/github/alondero/aerogaugerecomp"
CODES = {"IMPORT_ROM", "IMPORT_DRIVER", "EXPORT_SAVES", "RESTORE_SAVES", "EXPORT_DIAGNOSTICS"}


LAUNCHER_METHODS = (
    "private boolean hasRom(", "private void addRow(", "private static void showRow(", "private void refresh(",
    "private void showTouchControls(", "private void work(", "@Override protected void onActivityResult(",
    "private void importRom(", "private void exportSaves(", "private void restoreSaves(",
    "private void exportDiagnostics(",
)


def call_arguments(source, name):
    found = []
    for match in re.finditer(re.escape(name) + r"\(", source):
        depth, end = 1, match.end()
        while depth:
            depth += {"(": 1, ")": -1}.get(source[end], 0)
            end += 1
        found.append(source[match.end():end - 1])
    return found


def picker_requests():
    """Request code at every picker launch; the launcher's choose/create helpers forward theirs unchanged."""
    found = []
    for path in sorted(JAVA.glob("*.java")):
        source = path.read_text(encoding="utf-8")
        for arguments in call_arguments(source, "startActivityForResult"):
            found.append((path.name, arguments.rsplit(",", 1)[1].strip()))
        for helper in ("choose", "create"):
            for arguments in call_arguments(source, f" {helper}"):
                found.append((path.name, arguments.split(",", 1)[0].strip()))
    forwarded = {"request", "int request"}
    return [(name, code) for name, code in found if code not in forwarded]


class LauncherSourceTests(unittest.TestCase):
    def test_every_picker_uses_a_routed_request_code(self):
        requests = picker_requests()
        for name, code in requests:
            self.assertRegex(code, r"^PickerResults\.[A-Z_]+$", f"{name} starts a picker with {code}")
        self.assertEqual({code.split(".")[1] for _, code in requests}, CODES)

    def test_launcher_resources_exist(self):
        manifest = (APP / "AndroidManifest.xml").read_text(encoding="utf-8")
        launcher = re.search(r'<activity android:name="\.LauncherActivity"[^>]*>', manifest)
        self.assertIsNotNone(launcher)
        self.assertIn('android:theme="@style/Launcher"', launcher.group(0))
        styles = (APP / "res/values/styles.xml").read_text(encoding="utf-8")
        self.assertIn('<style name="Launcher"', styles)
        for color in re.findall(r"@color/(\w+)", styles):
            self.assertIn(f'<color name="{color}">', styles, f"@color/{color} is not defined")
        source = (JAVA / "LauncherActivity.java").read_text(encoding="utf-8")
        for drawable in set(re.findall(r"R\.drawable\.(\w+)", source)):
            self.assertTrue(list((APP / "res").glob(f"drawable*/{drawable}.*")), f"R.drawable.{drawable} is missing")

    def test_launcher_fonts_are_packaged(self):
        ui = (JAVA / "LauncherUi.java").read_text(encoding="utf-8")
        build = (ROOT / "scripts/build_android.py").read_text(encoding="utf-8")
        for font in re.findall(r'"assets/([\w-]+\.ttf)"', ui):
            self.assertIn(f'"{font}"', build, f"{font} is not a required packaged asset")


@unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "JDK not installed")
class HostJvmTests(unittest.TestCase):
    def run_java(self, sources, main, *arguments):
        with tempfile.TemporaryDirectory() as out:
            subprocess.run(["javac", "-encoding", "UTF-8", "-d", out, *map(str, sources)], check=True)
            result = subprocess.run(["java", "-cp", out, "io.github.alondero.aerogaugerecomp." + main, *arguments],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("OK", result.stdout)

    def test_each_picker_result_reaches_its_action(self):
        self.run_java([JAVA / "PickerResults.java", ROOT / "tests/android/PickerResultsTest.java"], "PickerResultsTest")

    def test_launcher_acts_on_results_confirms_restore_and_shares_settings(self):
        launcher, game, controls = (
            (JAVA / name).read_text(encoding="utf-8")
            for name in ("LauncherActivity.java", "GameActivity.java", "TouchControls.java"))
        choice = "touchChoices[i].setOnClickListener("
        listener = choice + call_arguments(launcher, "touchChoices[i].setOnClickListener")[0] + ");"
        game_arguments, = call_arguments(game, "new TouchControls")
        source = (ROOT / "tests/android/LauncherActivityTest.java").read_text(encoding="utf-8")
        for marker, text in (
            ("@LAUNCHER_METHODS@", "\n".join(method(launcher, name) for name in LAUNCHER_METHODS)),
            ("@TOUCH_CHOICE@", listener),
            ("@TOUCH_METHODS@", method(controls, "void setControllerConnected(")),
            ("@GAME_TOUCH_ARGUMENTS@", game_arguments),
        ):
            source = source.replace(marker, text)
        with tempfile.TemporaryDirectory(prefix="aero-launcher-") as temporary:
            test = Path(temporary) / "LauncherActivityTest.java"
            test.write_text(source, encoding="utf-8")
            files = Path(temporary) / "files"
            files.mkdir()
            self.run_java([JAVA / "PickerResults.java", JAVA / "TouchMode.java", test], "LauncherActivityTest", str(files))

    def test_touch_modes(self):
        self.run_java([JAVA / "TouchMode.java", ROOT / "tests/android/TouchModeTest.java"], "TouchModeTest")


if __name__ == "__main__":
    unittest.main()
