import copy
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

    def test_python_shebang_is_functional_not_a_comment(self):
        source = "#!/usr/bin/env python3\n# explanatory\ntext = '# not a comment'\n"
        comments = check_comments.scan_python(self.path("sample.py"), source)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].text, "# explanatory")

    def test_shell_hash_must_start_a_word(self):
        source = "#!/usr/bin/env bash\nvalue=foo#bar\nvalue=foo # real\necho '# not a comment'\n"
        comments = check_comments.scan_hash_lines(self.path("sample.sh"), source, shell_word_rules=True)
        self.assertEqual(len(comments), 1)
        self.assertEqual(comments[0].line, 3)
        self.assertTrue(comments[0].inline)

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
