"""The PS5 package: regional inputs, the bundled HD pack, version and release job."""
import json
import os
import struct
from pathlib import Path
import tempfile
import unittest
from unittest import mock
import zipfile

from scripts import build_ps5
from scripts.dependency_patches import patch_plan

ROOT = Path(__file__).resolve().parents[1]
UNKNOWN_COMPRESSION = 93

def re_search_icon(script):
    import re
    return re.search(r'shutil\.copy2\(ROOT / "([^"]+)", title / "sce_sys/icon0\.png"\)', script)

class HdTexturesTests(unittest.TestCase):
    def test_pack_starts_off_and_keeps_its_textures(self):
        with tempfile.TemporaryDirectory() as folder:
            release, title = Path(folder, "release"), Path(folder, "title")
            release.mkdir()
            (title / "licenses").mkdir(parents=True)
            manifest = {"id": "aerogauge-rt64-hd", "version": "1.0.0", "enabled_by_default": True}
            source = release / build_ps5.HD_PACK
            with zipfile.ZipFile(source, "w") as pack:
                pack.writestr("mod.json", json.dumps(manifest))
                pack.writestr("a.dds", b"texture bytes")
                pack.getinfo("a.dds").compress_type = UNKNOWN_COMPRESSION
            before = source.read_bytes()

            build_ps5.add_hd_textures(title, release)

            self.assertEqual(source.read_bytes(), before, "the downloaded pack must not change")
            with zipfile.ZipFile(title / "data/mods" / build_ps5.HD_PACK) as pack:
                self.assertEqual(sorted(pack.namelist()), ["a.dds", "mod.json"])
                self.assertEqual(json.loads(pack.read("mod.json")), manifest | {"enabled_by_default": False})
                texture = pack.getinfo("a.dds")
                self.assertEqual(texture.compress_type, UNKNOWN_COMPRESSION)
                with zipfile.ZipFile(source) as original:
                    self.assertEqual(texture.header_offset, original.getinfo("a.dds").header_offset)
            self.assertEqual([file.name for file in (title / "data").iterdir()], ["mods"],
                             "a settings file here would replace the player's on every update")
            self.assertFalse((title / "licenses/hd-textures").exists(),
                             "AeroGauge's texture release has no separate metadata ZIP")

class ArchConsistencyTests(unittest.TestCase):
    """Every object linked into the PS5 title must agree on the CPU arch: hlslpp's
    matrix types change alignment with AVX, so a unit built for a different arch
    reads another unit's structs at wrong offsets (the first console crash)."""

    def write_commands(self, folder, rows):
        path = Path(folder, "compile_commands.json")
        entries = [{"file": f"unit{i}.cpp", "command": cmd} for i, cmd in enumerate(rows)]
        path.write_text(json.dumps(entries), encoding="utf-8")
        return path

    def test_inconsistent_march_is_reported(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.write_commands(folder, [
                "clang -O3 -march=nehalem -c a.cpp",
                "clang -O3 -c b.cpp",
            ])
            error = build_ps5.arch_consistency_error(path)
            self.assertIsNotNone(error)
            self.assertIn("nehalem", error)

    def test_consistent_march_passes(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.write_commands(folder, [
                "clang -O3 -march=nehalem -c a.cpp",
                "clang -O2 -march=nehalem -c b.cpp",
            ])
            self.assertIsNone(build_ps5.arch_consistency_error(path))

    def test_consistent_default_arch_passes(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.write_commands(folder, [
                "clang -O3 -c a.cpp",
                "clang -O2 -c b.cpp",
            ])
            self.assertIsNone(build_ps5.arch_consistency_error(path))

    def test_missing_compile_commands_is_an_error(self):
        with tempfile.TemporaryDirectory() as folder:
            missing = Path(folder, "compile_commands.json")
            error = build_ps5.arch_consistency_error(missing)
            self.assertIsNotNone(error)

    def test_corrupt_compile_commands_is_an_error(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "compile_commands.json")
            path.write_text("{ not json", encoding="utf-8")
            error = build_ps5.arch_consistency_error(path)
            self.assertIsNotNone(error)

    def test_current_build_tree_is_consistent(self):
        path = ROOT / "build-ps5/game/compile_commands.json"
        if not path.exists():
            self.skipTest("no PS5 build tree on this machine")
        self.assertIsNone(build_ps5.arch_consistency_error(path))


class ToolchainTests(unittest.TestCase):
    def test_finds_versioned_lld_installed_by_lld_18(self):
        with mock.patch.object(build_ps5.shutil, "which",
                               side_effect=lambda name: "/usr/bin/ld.lld-18" if name == "ld.lld-18" else None):
            self.assertEqual(build_ps5.find_linker(), "/usr/bin/ld.lld-18")

    def test_finds_plain_lld_when_no_versioned_name_exists(self):
        with mock.patch.object(build_ps5.shutil, "which",
                               side_effect=lambda name: "/usr/bin/ld.lld" if name == "ld.lld" else None):
            self.assertEqual(build_ps5.find_linker(), "/usr/bin/ld.lld")

    def test_missing_lld_names_the_package(self):
        with mock.patch.object(build_ps5.shutil, "which", return_value=None):
            with self.assertRaisesRegex(RuntimeError, "lld-18"):
                build_ps5.find_linker()

    def test_game_build_recompiles_both_regions_before_the_cross_build(self):
        with tempfile.TemporaryDirectory() as folder, \
                mock.patch.object(build_ps5, "ROOT", Path(folder)), \
                mock.patch.object(build_ps5, "WORK", Path(folder, "build-ps5")), \
                mock.patch.object(build_ps5, "arch_consistency_error", return_value=None), \
                mock.patch.object(build_ps5, "run") as run:
            build_ps5.build_game({}, 2, "/usr/bin/clang-18", "/usr/bin/ld.lld-18")
        commands = [call.args for call in run.call_args_list]
        self.assertIn((Path(folder, "build-ps5/host/bin/N64Recomp"), "aerogauge.us.toml"), commands)
        japan = next(call for call in commands if any(str(part).replace("\\", "/").endswith("scripts/recompile_japan.py") for part in call))
        self.assertEqual(Path(japan[-1]), Path(folder, "build-ps5/host/bin/N64Recomp"))
        self.assertIn((Path(folder, "build-ps5/host/bin/RSPRecomp"), "aspMain.us.toml"), commands)
        configure = next(call for call in commands
                         if call[:2] == ("cmake", "-S") and call[2] == Path(folder))
        self.assertIn(f"-DAERO_HOST_TOOLS={Path(folder, 'build-ps5/host/bin')}", configure)
        self.assertFalse(any("GUEST_CLANG" in argument or "GUEST_LINKER" in argument
                             for argument in configure if isinstance(argument, str)))

class PackageDefinitionTests(unittest.TestCase):
    def test_title_ids_are_the_reserved_aerogauge_pair(self):
        game = json.loads((ROOT / "ps5/sce_sys/game.json").read_text(encoding="utf-8"))
        console = json.loads((ROOT / "ps5/sce_sys/console-test.json").read_text(encoding="utf-8"))
        self.assertEqual(game["titleId"], "PPSA91301")
        self.assertEqual(console["titleId"], "PPSA91302")
        self.assertNotEqual(game["contentId"], console["contentId"])
        for values in (game, console):
            self.assertEqual(values["conceptId"], values["titleId"][-5:])
            self.assertRegex(values["contentId"], rf"^UP9000-{values['titleId']}_00-.{{16}}$")

    def test_game_icon_is_the_console_size(self):
        script = (ROOT / "scripts/build_ps5.py").read_text(encoding="utf-8")
        match = re_search_icon(script)
        self.assertIsNotNone(match, "the game package must name its icon source")
        icon = ROOT / match.group(1)
        data = icon.read_bytes()
        self.assertTrue(data.startswith(bytes([0x89]) + b"PNG"), icon)
        self.assertEqual(struct.unpack(">II", data[16:24]), (512, 512),
                         "sce_sys/icon0.png must be a 512x512 PNG")

    def test_version_follows_the_release_environment(self):
        with mock.patch.dict(os.environ, {"AERO_VERSION": "v1.2.3"}):
            self.assertEqual(build_ps5.content_version(), "01.002.003")
        with mock.patch.dict(os.environ, {"AERO_VERSION": "0.10.2-dryrun"}, clear=True):
            self.assertEqual(build_ps5.content_version(), "00.010.002")
        with mock.patch.dict(os.environ, {}, clear=True):
            self.assertEqual(build_ps5.content_version(), "00.000.000")

    def test_patch_series_has_ps5_platform_support(self):
        plan = patch_plan(ROOT, "ps5")
        expected = {
            "lib/N64ModernRuntime": {"0084-runtime-ps5-window-and-threads.patch", "0090-runtime-ps5-guest-memory.patch"},
            "lib/rt64": {"0085-rt64-ps5-platform.patch", "0091-rt64-external-build-targets.patch"},
            "lib/RecompFrontend": {"0086-recompfrontend-ps5-window.patch", "0092-recompfrontend-ps5-mods.patch"},
            "lib/rt64/src/contrib/plume": {"0087-plume-ps5-linked-driver.patch"},
            "build-ps5/deps/SDL": {"0088-sdl-ps5-video.patch", "0089-sdl-ps5-audio-and-controller.patch"},
        }
        for repository, patches in expected.items():
            names = {patch.name for patch in plan[ROOT / repository]}
            self.assertTrue(patches <= names, f"{repository}: {sorted(patches - names)}")
        integration = ROOT / "patches/0016-recompfrontend-integration.patch"
        self.assertIn(integration, plan[ROOT / "lib/RecompFrontend"])

    def test_game_sources_use_the_console_boundaries(self):
        main = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        self.assertIn('ps5_game_start();', main)
        self.assertIn('option[] = "--data"', main)
        self.assertIn('folder[] = PS5_DATA_FOLDER', main)
        self.assertIn('defined(__linux__) || defined(__PROSPERO__)', main)
        self.assertIn('!defined(__ANDROID__) && !defined(__PROSPERO__)', main)
        renderer = (ROOT / "src/rt64_renderer.cpp").read_text(encoding="utf-8")
        self.assertIn('defined(__linux__) || defined(__ANDROID__) || defined(__PROSPERO__)', renderer)
        texture_ui = (ROOT / "src/ui/aero_texture_pack_ui.cpp").read_text(encoding="utf-8")
        self.assertIn('!defined(__ANDROID__) && !defined(__PROSPERO__)', texture_ui)
        crash = (ROOT / "src/aero_crash.cpp").read_text(encoding="utf-8")
        self.assertIn('read_symlink("/proc/self/exe", error)', crash)

    def test_cmake_builds_a_static_game_library(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("include(cmake/Ps5.cmake)", cmake)
        self.assertIn("add_library(aerogauge_modern STATIC ${AERO_SOURCES} ps5/platform.cpp)", cmake)
        toolchain = (ROOT / "cmake/ps5/toolchain.cmake").read_text(encoding="utf-8")
        self.assertIn("set(AERO_PS5 TRUE)", toolchain)
        self.assertIn("set(CMAKE_SYSTEM_NAME FreeBSD)", toolchain)

class ReleaseTests(unittest.TestCase):
    def test_build_contracts_watch_the_ps5_port(self):
        workflow = (ROOT / ".github/workflows/build-contracts.yml").read_text(encoding="utf-8")
        for pattern in ("ps5/**", "scripts/build_ps5.py", "tests/test_ps5_*.py"):
            self.assertIn(f'"{pattern}"', workflow)

    def test_the_release_publishes_the_package(self):
        workflow = (ROOT / ".github/workflows/build-release.yml").read_text(encoding="utf-8")
        release = workflow[workflow.index("\n  release:\n"):]
        self.assertIn("build-ps5", release.split("runs-on", 1)[0])
        self.assertIn("-ps5.zip", release)
        self.assertIn('"${ps5[0]}"', release)
        self.assertEqual(release.count('"${ps5[0]}"'), 2,
                         "the PS5 zip must be checked and passed to gh release create")
        title = json.loads((ROOT / "ps5/sce_sys/game.json").read_text(encoding="utf-8"))["titleId"]
        self.assertIn(f"-ps5.zip\" {title}", workflow)
        verifier = (ROOT / ".claude/skills/release/scripts/verify-release.sh").read_text(encoding="utf-8")
        self.assertIn("-ps5.zip", verifier)

if __name__ == "__main__":
    unittest.main()
