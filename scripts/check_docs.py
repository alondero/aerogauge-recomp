"""Check repository documentation and patch metadata without a ROM or build."""

from __future__ import annotations

import argparse
import os
import re
import sys
from pathlib import Path, PurePosixPath, PureWindowsPath
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parent.parent
EXCLUDED: set[Path] = set()
ROOT_MARKDOWN = [
    ROOT / "README.md",
    ROOT / "BUILDING.md",
    ROOT / "CONTRIBUTING.md",
    ROOT / "CLAUDE.md",
    ROOT / ".github" / "pull_request_template.md",
]
REQUIRED = ROOT_MARKDOWN + [
    ROOT / "docs" / "README.md",
    ROOT / "docs" / "architecture.md",
    ROOT / "docs" / "testing.md",
    ROOT / "docs" / "debugging.md",
    ROOT / "docs" / "configuration.md",
    ROOT / "docs" / "glossary.md",
    ROOT / "docs" / "controllers.md",
    ROOT / "docs" / "peer-projects.md",
    ROOT / "docs" / "frontend.md",
    ROOT / "docs" / "reference" / "rom.md",
    ROOT / "docs" / "reference" / "runtime.md",
    ROOT / "docs" / "reference" / "renderer.md",
    ROOT / "docs" / "reference" / "audio.md",
    ROOT / "patches" / "README.md",
    ROOT / ".github" / "ISSUE_TEMPLATE" / "bug_report.md",
    ROOT / ".github" / "ISSUE_TEMPLATE" / "feature_request.md",
]

RELEASE_VERIFY_SCRIPT = (
    ROOT / ".claude" / "skills" / "release" / "scripts" / "verify-release.sh"
)
RELEASE_WORKFLOW = ROOT / ".github" / "workflows" / "build-release.yml"
EXPECTED_ASSETS_RE = re.compile(
    r"^[ \t]*EXPECTED_ASSETS=\((.*?)^[ \t]*\)", re.DOTALL | re.MULTILINE
)

LINK_RE = re.compile(r"\[[^\]\n]+\]\(([^)\n]+)\)")
SCRIPT_RE = re.compile(
    r"(?<![\w./-])"
    r"((?:\.claude/skills/release/)?(?:scripts|tests|tools)/[\w./-]+\.(?:py|ps1|sh|gdb|toml)"
    r"|build\.(?:ps1|sh))"
)
DRIVE_PATH_RE = re.compile(r"(?<![\w])(?:[A-Za-z]:[\\/]|\\\\)")
POSIX_PATH_RE = re.compile(r"(?<![\w:])/(?:Users|home|mnt|private|var)/")
PRIVATE_URL_RE = re.compile(
    r"(?i)(?:claude\.ai|chat\.openai\.com|chatgpt\.com/share|openai\.com/share)"
)
PLACEHOLDER_URL_RE = re.compile(
    r"(?i)https?://(?:example\.(?:com|org|net)|localhost(?:[:/)]|$)|"
    r"github\.com/\.\.\.|[^\s)<>]*<[^>\n]+>)"
)
PATCH_HUNK_RE = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")

STANDALONE_TESTS = [
    "tests/test_aspect_overscan.cpp",
    "tests/test_draw_distance.cpp",
    "tests/test_viewproj_decompose.cpp",
    "tests/test_warp_gating.cpp",
    "tests/test_audio_oversize_guard.cpp",
    "tests/test_savestate_roundtrip.ps1",
    "tests/test_savestate_hotkey.ps1",
]


def markdown_files() -> list[Path]:
    files = []
    for path in ROOT_MARKDOWN:
        if path.is_file():
            files.append(path)
    for path in (ROOT / ".github").rglob("*.md"):
        files.append(path)
    for path in (ROOT / "docs").rglob("*.md"):
        if path not in EXCLUDED:
            files.append(path)
    for path in (ROOT / "assets").rglob("*.md"):
        if path not in EXCLUDED:
            files.append(path)
    for path in (ROOT / "patches").rglob("*.md"):
        if path not in EXCLUDED:
            files.append(path)
    for path in (ROOT / ".claude").rglob("*.md"):
        if path not in EXCLUDED:
            files.append(path)
    return sorted(set(files))


def line_number(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def local_link_target(raw_target: str) -> str | None:
    target = raw_target.strip()
    if target.startswith("<"):
        close = target.find(">")
        if close < 0:
            return target
        target = target[1:close]
    else:
        target = target.split()[0] if target.split() else ""
    if not target or target.startswith("#"):
        return None
    parsed = urlsplit(target)
    if parsed.scheme or parsed.netloc:
        return None
    return unquote(parsed.path)


def is_absolute_machine_path(target: str) -> bool:
    return (
        PureWindowsPath(target).drive != ""
        or PureWindowsPath(target).is_absolute()
        or PurePosixPath(target).is_absolute()
    )


def heading_anchors(text: str) -> set[str]:
    anchors: set[str] = set()
    counts: dict[str, int] = {}
    for line in text.splitlines():
        match = re.match(r"^\s{0,3}#{1,6}\s+(.+?)\s*#*\s*$", line)
        if not match:
            continue
        title = re.sub(r"<[^>]+>", "", match.group(1)).lower()
        slug = re.sub(r"[^\w\s-]", "", title, flags=re.UNICODE)
        slug = re.sub(r"\s+", "-", slug).strip("-")
        if not slug:
            continue
        index = counts.get(slug, 0)
        counts[slug] = index + 1
        anchors.add(slug if index == 0 else f"{slug}-{index}")
    anchors.update(re.findall(r"(?:id|name)=[\"']([^\"']+)[\"']", text, flags=re.IGNORECASE))
    return anchors


def check_generated_syms(required_regions=()) -> list[str]:
    # The generator writes into the repo. Restore exact output bytes even on
    # failure; compare against the working copy, which may include new inputs.
    import subprocess
    errors = []
    for region, stem, variable, outputs in (
        ("us", "AeroGauge (USA)", "ROM_FILENAME", ("aerogauge.syms.toml", "aerogauge.us.toml")),
        ("jp", "AeroGauge (Japan) (Rev A)", "JAPAN_ROM_FILENAME", ("aerogauge.jp.syms.toml", "aerogauge.jp.toml")),
    ):
        configured = os.environ.get(variable)
        candidates = [ROOT / configured] if configured else [
            ROOT / f"{stem}.{extension}" for extension in ("z64", "n64", "v64")]
        rom_path = next((path for path in candidates if path.is_file()), None)
        paths = [ROOT / name for name in outputs]
        if rom_path is None or any(not path.is_file() for path in paths):
            if region in required_regions:
                errors.append(f"{region}: required generated-output check is missing its ROM or tracked TOML files")
            else:
                print(f"Skipped {region} TOML sync check (ROM or tracked outputs not present).")
            continue
        snapshot = {path: path.read_bytes() for path in paths}
        try:
            result = subprocess.run(
                [sys.executable, "-B", str(ROOT / "scripts/gen_syms_toml.py"),
                 "--region", region, "--rom", str(rom_path.resolve())],
                cwd=str(ROOT), capture_output=True, text=True)
            if result.returncode != 0:
                errors.append(f"{region}: scripts/gen_syms_toml.py failed: "
                              + (result.stderr or result.stdout).strip())
                continue
            for path in paths:
                if not path.is_file() or path.read_bytes() != snapshot[path]:
                    errors.append(f"{path.relative_to(ROOT)}: generator output differs from working copy; "
                                  f"run scripts/gen_syms_toml.py --region {region}, then commit the updated file.")
            print(f"Checked {region} generated TOML against scripts/gen_syms_toml.py.")
        finally:
            for path, data in snapshot.items():
                path.write_bytes(data)
    return errors


def check_patch_hunks() -> list[str]:
    errors: list[str] = []
    for path in sorted((ROOT / "patches").glob("*.patch")):
        current: tuple[int, int, int, int, int] | None = None

        def finish_hunk() -> None:
            if current is None:
                return
            line_number_, expected_old, expected_new, actual_old, actual_new = current
            if (actual_old, actual_new) != (expected_old, expected_new):
                errors.append(
                    f"{path.relative_to(ROOT)}:{line_number_}: patch hunk counts "
                    f"expect old {expected_old}/new {expected_new}, "
                    f"counted old {actual_old}/new {actual_new}"
                )

        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            match = PATCH_HUNK_RE.match(line)
            if match:
                finish_hunk()
                current = (
                    number,
                    int(match.group(2) or "1"),
                    int(match.group(4) or "1"),
                    0,
                    0,
                )
                continue
            if line.startswith("diff --git "):
                finish_hunk()
                current = None
                continue
            if current is None or line == r"\ No newline at end of file":
                continue
            line_number_, expected_old, expected_new, actual_old, actual_new = current
            if line.startswith(" "):
                actual_old += 1
                actual_new += 1
            elif line.startswith("+"):
                actual_new += 1
            elif line.startswith("-"):
                actual_old += 1
            else:
                errors.append(
                    f"{path.relative_to(ROOT)}:{number}: invalid line inside patch hunk"
                )
            current = (
                line_number_,
                expected_old,
                expected_new,
                actual_old,
                actual_new,
            )
        finish_hunk()
    return errors


def check_release_assets() -> list[str]:
    # The Build & Release workflow uploads the release assets and
    # verify-release.sh asserts they are present. If the two lists drift, the
    # verifier silently stops checking the newest platform's artifact (the
    # Android APK was missing from this list when the port first shipped), so
    # fail the docs check whenever they disagree.
    if not RELEASE_VERIFY_SCRIPT.is_file() or not RELEASE_WORKFLOW.is_file():
        return []

    verify_text = RELEASE_VERIFY_SCRIPT.read_text(encoding="utf-8")
    block = EXPECTED_ASSETS_RE.search(verify_text)
    if not block:
        return [
            f"{RELEASE_VERIFY_SCRIPT.relative_to(ROOT)}: EXPECTED_ASSETS array not found"
        ]
    expected = set(re.findall(r'"([^"]+)"', block.group(1)))

    workflow_text = RELEASE_WORKFLOW.read_text(encoding="utf-8")
    # Release assets are versioned for launcher compatibility. The release job
    # selects the exact artifact files with globs because the workflow input's
    # leading "v" is stripped at package time. Compare those globs with the
    # verifier's Bash variable form after normalizing both to '*'.
    uploaded = {
        PurePosixPath(token).name
        for token in re.findall(
            r"(?<![\w./-])(artifacts/\S*aerogauge-recomp-[^\s)]+)", workflow_text
        )
    }
    expected = {name.replace("${VERSION_NO_V}", "*") for name in expected}

    errors: list[str] = []
    for name in sorted(expected - uploaded):
        errors.append(
            f"{RELEASE_VERIFY_SCRIPT.relative_to(ROOT)}: EXPECTED_ASSETS checks "
            f"{name}, which the release workflow does not upload"
        )
    for name in sorted(uploaded - expected):
        errors.append(
            f"{RELEASE_WORKFLOW.relative_to(ROOT)}: release workflow uploads "
            f"{name}, which EXPECTED_ASSETS does not check"
        )
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--require-generated", nargs="+", choices=("us", "jp"), default=[])
    args = parser.parse_args()
    errors: list[str] = []

    for path in REQUIRED:
        if not path.is_file():
            errors.append(f"missing required document: {path.relative_to(ROOT)}")

    files = markdown_files()
    for path in files:
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT)

        for match in LINK_RE.finditer(text):
            raw_target = match.group(1)
            target_text = raw_target.strip()
            if target_text.startswith("<"):
                close = target_text.find(">")
                if close < 0:
                    target_text = target_text[1:]
                else:
                    target_text = target_text[1:close]
            else:
                target_text = target_text.split()[0] if target_text.split() else ""
            parsed_target = urlsplit(target_text)
            target = local_link_target(raw_target)
            if target is None:
                continue
            if is_absolute_machine_path(target):
                errors.append(
                    f"{rel}:{line_number(text, match.start())}: absolute local link: {raw_target}"
                )
                continue
            resolved = (path.parent / target).resolve()
            if not resolved.exists():
                errors.append(
                    f"{rel}:{line_number(text, match.start())}: broken local link: {raw_target}"
                )
            elif parsed_target.fragment and resolved.suffix.lower() in {".md", ".markdown"}:
                target_anchors = heading_anchors(resolved.read_text(encoding="utf-8"))
                fragment = unquote(parsed_target.fragment)
                if fragment not in target_anchors:
                    errors.append(
                        f"{rel}:{line_number(text, match.start())}: broken local anchor: {raw_target}"
                    )

        for pattern, label in (
            (DRIVE_PATH_RE, "machine-specific drive or UNC path"),
            (POSIX_PATH_RE, "machine-specific POSIX path"),
            (PRIVATE_URL_RE, "private-session URL"),
            (PLACEHOLDER_URL_RE, "placeholder URL"),
        ):
            for match in pattern.finditer(text):
                errors.append(
                    f"{rel}:{line_number(text, match.start())}: {label}: {match.group(0)}"
                )

        for match in SCRIPT_RE.finditer(text):
            referenced = (ROOT / match.group(1)).resolve()
            if not referenced.is_file():
                errors.append(
                    f"{rel}:{line_number(text, match.start())}: "
                    f"missing referenced script: {match.group(1)}"
                )

    cmake_files = [ROOT / "CMakeLists.txt"]
    cmake_files.extend(sorted((ROOT / "cmake").rglob("*.cmake")))
    cmake = "\n".join(path.read_text(encoding="utf-8") for path in cmake_files)
    testing = (ROOT / "docs" / "testing.md").read_text(encoding="utf-8")
    ctest_names = re.findall(
        r"add_test\s*\(\s*NAME\s+([A-Za-z0-9_]+)", cmake, flags=re.IGNORECASE
    )
    for name in ctest_names:
        if name not in testing:
            errors.append(f"docs/testing.md does not document CTest name: {name}")

    for test_path in STANDALONE_TESTS:
        if Path(test_path).name not in testing:
            errors.append(f"docs/testing.md does not document standalone test: {test_path}")

    errors.extend(check_patch_hunks())
    errors.extend(check_generated_syms(args.require_generated))
    errors.extend(check_release_assets())

    if errors:
        print("Documentation check failed:")
        for error in errors:
            print(f"- {error}")
        return 1

    print(f"Documentation check passed ({len(files)} Markdown files; no ROM required).")
    print(f"Checked {len(ctest_names)} CTest names against docs/testing.md.")
    print(f"Checked {len(STANDALONE_TESTS)} standalone test references against docs/testing.md.")
    print(
        f"Checked {len(list((ROOT / 'patches').glob('*.patch')))} patch files for "
        "matching hunk counts."
    )
    if RELEASE_VERIFY_SCRIPT.is_file() and RELEASE_WORKFLOW.is_file():
        print('Checked release assets agree between the workflow and verify-release.sh.')
    return 0


if __name__ == "__main__":
    sys.exit(main())
