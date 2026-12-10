import copy
import os
import subprocess
import unittest
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_comments


class CommentScannerTests(unittest.TestCase):
    def path(self, name):
        return ROOT / "tests" / "fixtures" / name

    def test_c_comments_ignore_strings_and_raw_strings(self):
        source = "const char* text = \"// not a comment\"; // real\nauto json = R\"({\"x\":\"/* no */\"})\";\n/* block\ncontinues */\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual([comment.kind for comment in comments], ["c_line", "c_block"])
        self.assertEqual(comments[0].line, 1)
        self.assertTrue(comments[0].inline)
        self.assertEqual(comments[1].end_line, 4)

    def test_c_line_comment_excludes_crlf_carriage_return(self):
        source = "int value;  // real\r\nint next;\r\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].text, "// real")
        self.assertEqual(comments[0].end_column, source.splitlines()[0].index("// real") + len("// real"))

    def test_c_digit_separators_do_not_hide_comments(self):
        source = (
            "auto thousands = 1'000; // after thousand\n"
            "auto millions = 1'000'000;\n"
            "// after million\n"
            "auto billions = 1'000'000'000ull; // after billion\n"
            "auto hexed = 0xFF'00FF;\n"
            "// after hexadecimal\n"
            "auto both = 1'000 + 'x'; // after character\n"
        )
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual([comment.text for comment in comments], [
            "// after thousand",
            "// after million",
            "// after billion",
            "// after hexadecimal",
            "// after character",
        ])

    def test_c_utf8_character_literal_does_not_hide_comments(self):
        source = "auto glyph = u8'x'; // after utf8 character\nauto digit = u8'8'; // after utf8 digit\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual([comment.text for comment in comments], ["// after utf8 character", "// after utf8 digit"])

    def test_c_line_comment_includes_backslash_spliced_lines(self):
        source = "// first \\\ncontinues // same logical comment\nint value; // real\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual(len(comments), 2)
        self.assertEqual(comments[0].line, 1)
        self.assertEqual(comments[0].end_line, 2)
        self.assertEqual(comments[1].text, "// real")

    def test_spdx_and_copyright_lines_are_functional_directives(self):
        source = "// SPDX-License-Identifier: GPL-3.0-or-later\n// Copyright contributors\n// (c) 2026 Example contributor\nint value;\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual(comments, [])

    def test_spdx_does_not_exempt_an_explanatory_comment(self):
        source = "// SPDX-License-Identifier: GPL-3.0-or-later\n// explanatory\nint value;\n"
        comments = check_comments.scan_c_like(self.path("sample.cpp"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].text, "// explanatory")

    def test_python_shebang_is_functional_not_a_comment(self):
        source = "#!/usr/bin/env python3\n# explanatory\ntext = '# not a comment'\n"
        comments = check_comments.scan_python(self.path("sample.py"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].text, "# explanatory")

    def test_unparseable_python_fails_the_ratchet(self):
        path = ROOT / "tests" / f"tmp_comment_scan_error_{os.getpid()}.py"
        path.write_text("value = (1 # explanatory\n", encoding="utf-8", newline="\n")
        try:
            result = subprocess.run(
                [sys.executable, "-B", str(ROOT / "scripts" / "check_comments.py")],
                cwd=ROOT,
                text=True,
                capture_output=True,
                check=False,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(path.name, result.stderr)
        finally:
            path.unlink(missing_ok=True)

    def test_shell_hash_must_start_a_word(self):
        source = "#!/usr/bin/env bash\nvalue=foo#bar\nvalue=foo # real\necho '# not a comment'\n"
        comments = check_comments.scan_hash_lines(self.path("sample.sh"), source, shell_word_rules=True)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].line, 3)
        self.assertTrue(comments[0].inline)

    def test_shell_command_substitution_keeps_quote_state(self):
        source = (
            "#!/usr/bin/env bash\n"
            "LIST=\"$(jq -r --arg base \"${BASE}\" \\\n"
            "  '.[] | \"- **PR #\\(.number)**\"' \\\n"
            "  \"${FILE}\")\"\n"
            "# after substitution\n"
            "count=${#LIST}\n"
            "total=$(( count + 1 )) # after arithmetic\n"
        )
        comments = check_comments.scan_file_source(self.path("sample.sh"), source)
        self.assertEqual([comment.text for comment in comments], ["# after substitution", "# after arithmetic"])

    def test_cmake_hash_inside_bracket_argument_is_not_a_comment(self):
        source = "set(value [[\n# not a comment\n]])\n# real\n"
        comments = check_comments.scan_cmake(self.path("sample.cmake"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].text, "# real")

    def test_cmake_bracket_comment_is_one_multiline_comment(self):
        source = "#[[\n# inside the bracket comment\n]]\nset(value yes) # real\n"
        comments = check_comments.scan_cmake(self.path("sample.cmake"), source)
        self.assertEqual(len(comments), 2)
        self.assertEqual(comments[0].line, 1)
        self.assertEqual(comments[0].end_line, 3)
        self.assertEqual(comments[1].text, "# real")

    def test_powershell_block_and_here_string(self):
        source = "<# block\ncontinues #>\nAdd-Type @'\n# not powershell\n'@\n# real\n"
        comments = check_comments.scan_powershell(self.path("sample.ps1"), source)
        self.assertEqual([comment.kind for comment in comments], ["powershell_block", "powershell_line"])
        self.assertEqual(comments[0].end_line, 2)
        self.assertEqual(comments[1].line, 6)

    def test_xml_manifest_comments_are_scanned(self):
        source = "<assembly>\n<!-- manifest decision -->\n<application />\n</assembly>\n"
        comments = check_comments.scan_xml(self.path("sample.manifest"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(check_comments.normalized_body(comments[0].text, "xml"), "manifest decision")

    def test_configuration_hash_comments_reset_quotes_on_each_line(self):
        source = "name: Don't stop\nvalue: \"# not a comment\" # real\nversion=\"${TAG#v}\"\n# heading\n"
        comments = check_comments.scan_file_source(self.path("sample.yml"), source)
        self.assertEqual([comment.text for comment in comments], ["# real", "# heading"])

    def test_gradle_and_android_xml_comments_are_scanned(self):
        gradle = check_comments.scan_file_source(self.path("build.gradle"), "android { } // explanatory\n")
        self.assertEqual([comment.text for comment in gradle], ["// explanatory"])
        xml = check_comments.scan_file_source(self.path("lint.xml"), "<lint>\n<!-- suppression reason -->\n</lint>\n")
        self.assertEqual(len(xml), 1)

    def test_scope_skips_vendored_and_ignored_files_but_scans_new_roots(self):
        scanned = {check_comments.posix_path(path) for path in check_comments.scanned_files(ROOT)}
        self.assertIn("android/app/build.gradle", scanned)
        self.assertIn(".github/workflows/docs.yml", scanned)
        self.assertIn("tools/rom/romlib.py", scanned)
        self.assertIn("aerogauge.us.toml", scanned)
        self.assertNotIn("android/gradlew", scanned)
        self.assertNotIn("src/aspMain.cpp", scanned)

    def test_baseline_only_holds_generated_recompiler_outputs(self):
        baseline = check_comments.load_baseline(check_comments.BASELINE)
        self.assertLessEqual(set(baseline["files"]), {
            "aerogauge.syms.toml",
            "aerogauge.us.toml",
            "aerogauge.jp.syms.toml",
            "aerogauge.jp.toml",
        })

    def test_baseline_permits_deletion_but_rejects_new_comments(self):
        source = "// one\n// two\n"
        path = self.path("sample.cpp")
        existing = check_comments.scan_c_like(path, source)
        baseline = check_comments.baseline_data(existing)
        self.assertEqual(check_comments.check_comments(existing, copy.deepcopy(baseline)), [])
        self.assertEqual(check_comments.check_comments(existing[:1], copy.deepcopy(baseline)), [])
        edited = check_comments.scan_c_like(path, "// one\n// edited\n")
        failures = check_comments.check_comments(edited, copy.deepcopy(baseline))
        self.assertEqual(len(failures), 1)
        self.assertEqual(failures[0].text, "// edited")

    def test_duplicate_comments_require_duplicate_baseline_entries(self):
        source = "// same\n// same\n"
        existing = check_comments.scan_c_like(self.path("sample.cpp"), source)
        baseline = check_comments.baseline_data(existing[:1])
        failures = check_comments.check_comments(existing, baseline)
        self.assertEqual(len(failures), 1)


if __name__ == "__main__":
    unittest.main()
