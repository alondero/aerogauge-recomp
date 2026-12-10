#!/usr/bin/env python3
import argparse
import bisect
import copy
import hashlib
import io
import json
import re
import subprocess
import sys
import tokenize
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / "scripts" / "comment_baseline.json"
C_EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".java", ".rc", ".gradle"}
XML_EXTENSIONS = {".manifest", ".xml"}
HASH_LINE_EXTENSIONS = {".yml", ".yaml", ".toml", ".properties"}
HASH_LINE_NAMES = {".gitignore", ".gitattributes", "force_stub.txt", "force_stub.jp.txt"}
SCANNED_DIRECTORIES = ("src", "tests", "scripts", "cmake", "android", "tools", ".github", ".claude")
SCANNED_FILES = (
    "CMakeLists.txt",
    "build.ps1",
    "build.sh",
    ".gitignore",
    ".gitattributes",
    "aspMain.us.toml",
    "force_stub.txt",
    "force_stub.jp.txt",
    "aerogauge.syms.toml",
    "aerogauge.us.toml",
    "aerogauge.jp.syms.toml",
    "aerogauge.jp.toml",
)
GENERATED_FILES = {"src/aspMain.cpp"}
VENDORED_FILES = {"android/gradlew", "android/gradlew.bat"}
RAW_STRING = re.compile(r"(?:u8|u|U|L)?R\"([^()\\\s]{0,16})\(")
BRACKET_OPEN = re.compile(r"\[(=*)\[")
COPYRIGHT_BODY = re.compile(r"^(?:copyright\b|\(c\)(?:\s|$))", re.IGNORECASE)


class ScanError(RuntimeError):
    pass


@dataclass(frozen=True)
class Comment:
    path: str
    line: int
    end_line: int
    column: int
    end_column: int
    kind: str
    inline: bool
    text: str
    fingerprint: str

    def inventory(self):
        return {
            "path": self.path,
            "line": self.line,
            "end_line": self.end_line,
            "column": self.column,
            "end_column": self.end_column,
            "kind": self.kind,
            "inline": self.inline,
            "text": self.text,
            "fingerprint": self.fingerprint,
        }


def posix_path(path):
    return path.relative_to(ROOT).as_posix()


def line_starts(text):
    starts = [0]
    for index, character in enumerate(text):
        if character == "\n":
            starts.append(index + 1)
    return starts


def location(starts, index):
    line_index = bisect.bisect_right(starts, index) - 1
    return line_index + 1, index - starts[line_index]


def end_location(starts, index):
    line, column = location(starts, max(0, index - 1))
    return line, column + 1


def normalized_body(text, kind):
    if kind in {"c_line", "hash", "powershell_line"}:
        body = text[2:] if kind == "c_line" else text[1:]
    elif kind == "c_block":
        body = text[2:-2]
    elif kind == "powershell_block":
        body = text[2:-2]
    elif kind == "xml":
        body = text[4:-3]
    else:
        body = text
    return " ".join(body.split())


def fingerprint(text, kind):
    return hashlib.sha256(normalized_body(text, kind).encode("utf-8")).hexdigest()


def make_comment(path, source, starts, start, end, kind):
    line, column = location(starts, start)
    end_line, end_column = end_location(starts, end)
    line_start = starts[line - 1]
    inline = bool(source[line_start:start].strip())
    text = source[start:end]
    return Comment(path, line, end_line, column, end_column, kind, inline, text, fingerprint(text, kind))


def functional_directive(text, kind):
    body = normalized_body(text, kind)
    return (
        body.startswith("SPDX-License-Identifier:")
        or body.startswith("SPDX-FileCopyrightText:")
        or COPYRIGHT_BODY.match(body) is not None
    )


def c_digit_separator(source, index):
    if index == 0 or index + 1 >= len(source):
        return False
    if index >= 2 and source[index - 2:index] == "u8":
        return False
    hexadecimal_digits = "0123456789abcdefABCDEF"
    return source[index - 1] in hexadecimal_digits and source[index + 1] in hexadecimal_digits


def c_line_comment_end(source, start):
    length = len(source)
    position = start
    while position < length:
        newline = source.find("\n", position)
        physical_end = length if newline < 0 else newline
        content_end = physical_end
        if content_end > position and source[content_end - 1] == "\r":
            content_end -= 1
        if newline < 0 or content_end == position or source[content_end - 1] != "\\":
            return content_end
        position = newline + 1
    return length


def scan_c_like(path, source):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    index = 0
    length = len(source)
    while index < length:
        raw_match = RAW_STRING.match(source, index)
        if raw_match and (index == 0 or not (source[index - 1].isalnum() or source[index - 1] == "_")):
            terminator = ")" + raw_match.group(1) + "\""
            end = source.find(terminator, raw_match.end())
            index = length if end < 0 else end + len(terminator)
            continue
        character = source[index]
        if character == "'" and c_digit_separator(source, index):
            index += 1
            continue
        if character in {'"', "'"}:
            quote = character
            index += 1
            while index < length:
                if source[index] == "\\":
                    index += 2
                    continue
                if source[index] == quote:
                    index += 1
                    break
                index += 1
            continue
        if source.startswith("//", index):
            end = c_line_comment_end(source, index)
            comment = make_comment(relative, source, starts, index, end, "c_line")
            if not functional_directive(comment.text, "c_line"):
                comments.append(comment)
            index = end
            continue
        if source.startswith("/*", index):
            close = source.find("*/", index + 2)
            end = length if close < 0 else close + 2
            comment = make_comment(relative, source, starts, index, end, "c_block")
            if not functional_directive(comment.text, "c_block"):
                comments.append(comment)
            index = end
            continue
        index += 1
    return comments


def scan_xml(path, source):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    for match in re.finditer(r"<!--.*?-->", source, re.DOTALL):
        comment = make_comment(relative, source, starts, match.start(), match.end(), "xml")
        if not functional_directive(comment.text, "xml"):
            comments.append(comment)
    return comments


def scan_python(path, source):
    relative = posix_path(path)
    comments = []
    try:
        tokens = tokenize.generate_tokens(io.StringIO(source).readline)
        for token in tokens:
            if token.type != tokenize.COMMENT:
                continue
            if token.start[0] == 1 and token.string.startswith("#!"):
                continue
            inline = bool(token.line[:token.start[1]].strip())
            if not functional_directive(token.string, "hash"):
                comments.append(Comment(
                    relative,
                    token.start[0],
                    token.end[0],
                    token.start[1],
                    token.end[1],
                    "hash",
                    inline,
                    token.string,
                    fingerprint(token.string, "hash"),
                ))
    except (SyntaxError, tokenize.TokenError) as error:
        raise ScanError(f"unable to scan Python comments in {relative}: {error}") from error
    return comments


def scan_hash_lines(path, source, shell_word_rules=False, quote_characters="\"'", multiline_quotes=True):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    quote = None
    escaped = False
    for line_number, line in enumerate(source.splitlines(), 1):
        index = 0
        if not multiline_quotes:
            quote = None
            escaped = False
        while index < len(line):
            character = line[index]
            if quote is not None:
                if escaped:
                    escaped = False
                elif character == "\\" and quote == '"':
                    escaped = True
                elif character == quote:
                    quote = None
                index += 1
                continue
            if character in quote_characters:
                quote = character
                index += 1
                continue
            if character == "#":
                word_start = index == 0 or line[index - 1].isspace() or line[index - 1] in ";|&(){}<>"
                if not shell_word_rules or word_start:
                    if not (line_number == 1 and line.startswith("#!")):
                        absolute = starts[line_number - 1] + index
                        end = starts[line_number - 1] + len(line)
                        comment = make_comment(relative, source, starts, absolute, end, "hash")
                        if not functional_directive(comment.text, "hash"):
                            comments.append(comment)
                    break
            index += 1
    return comments


def scan_shell(path, source):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    contexts = []
    index = 0
    length = len(source)
    while index < length:
        character = source[index]
        context = contexts[-1] if contexts else None
        if context == "single":
            if character == "'":
                contexts.pop()
            index += 1
            continue
        if character == "\\":
            index += 2
            continue
        if character == "$" and source.startswith("$(", index):
            contexts.append("substitution")
            index += 2
            continue
        if context == "double":
            if character == '"':
                contexts.pop()
            index += 1
            continue
        if character == "'":
            contexts.append("single")
        elif character == '"':
            contexts.append("double")
        elif character == "(" and context == "substitution":
            contexts.append("substitution")
        elif character == ")" and context == "substitution":
            contexts.pop()
        elif character == "#":
            previous = source[index - 1] if index else "\n"
            parameter = previous == "{" and index >= 2 and source[index - 2] == "$"
            word_start = previous.isspace() or previous in ";|&(){}<>"
            if word_start and not parameter and not (index == 0 and source.startswith("#!")):
                end = source.find("\n", index)
                if end < 0:
                    end = length
                if end > index and source[end - 1] == "\r":
                    end -= 1
                comment = make_comment(relative, source, starts, index, end, "hash")
                if not functional_directive(comment.text, "hash"):
                    comments.append(comment)
                index = end
                continue
        index += 1
    return comments


def cmake_bracket_end(source, match):
    close = "]" + match.group(1) + "]"
    close_index = source.find(close, match.end())
    return len(source) if close_index < 0 else close_index + len(close)


def cmake_line_end(source, start):
    end = source.find("\n", start)
    if end < 0:
        end = len(source)
    if end > start and source[end - 1] == "\r":
        end -= 1
    return end


def scan_cmake(path, source):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    index = 0
    length = len(source)
    quote = False
    while index < length:
        if quote:
            if source[index] == "\\":
                index += 2
                continue
            if source[index] == '"':
                quote = False
            index += 1
            continue
        character = source[index]
        if character == '"':
            quote = True
            index += 1
            continue
        bracket = BRACKET_OPEN.match(source, index)
        if bracket:
            index = cmake_bracket_end(source, bracket)
            continue
        if character == "#":
            bracket = BRACKET_OPEN.match(source, index + 1)
            end = cmake_bracket_end(source, bracket) if bracket else cmake_line_end(source, index)
            comment = make_comment(relative, source, starts, index, end, "hash")
            if not functional_directive(comment.text, "hash"):
                comments.append(comment)
            index = end
            continue
        index += 1
    return comments


def scan_powershell(path, source):
    starts = line_starts(source)
    relative = posix_path(path)
    comments = []
    index = 0
    length = len(source)
    quote = None
    while index < length:
        if quote is not None:
            if quote == "'" and source.startswith("''", index):
                index += 2
                continue
            if quote == '"' and source[index] == "`":
                index += 2
                continue
            if source[index] == quote:
                quote = None
            index += 1
            continue
        if source.startswith("@'", index) or source.startswith('@"', index):
            delimiter = "'@" if source[index + 1] == "'" else '"@'
            after_opener = index + 2
            if after_opener < length and source[after_opener] in "\r\n":
                opener_end = source.find("\n", index)
                if opener_end >= 0:
                    closing = re.search(r"(?m)^" + re.escape(delimiter), source[opener_end + 1:])
                    if closing:
                        index = opener_end + 1 + closing.end()
                        continue
        character = source[index]
        if character in {"'", '"'}:
            quote = character
            index += 1
            continue
        if source.startswith("<#", index):
            close = source.find("#>", index + 2)
            end = length if close < 0 else close + 2
            comment = make_comment(relative, source, starts, index, end, "powershell_block")
            if not functional_directive(comment.text, "powershell_block"):
                comments.append(comment)
            index = end
            continue
        if character == "#":
            end = source.find("\n", index)
            if end < 0:
                end = length
            if end > index and source[end - 1] == "\r":
                end -= 1
            comment = make_comment(relative, source, starts, index, end, "powershell_line")
            if not functional_directive(comment.text, "powershell_line"):
                comments.append(comment)
            index = end
            continue
        index += 1
    return comments


def unignored_files(root, directories):
    try:
        result = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", *directories],
            capture_output=True,
            check=True,
        )
    except (OSError, subprocess.CalledProcessError):
        return None
    names = [name for name in result.stdout.decode("utf-8", errors="surrogateescape").split("\0") if name]
    return sorted(root / name for name in set(names))


def scanned_files(root):
    directories = [directory for directory in SCANNED_DIRECTORIES if (root / directory).exists()]
    files = unignored_files(root, directories) if directories else []
    if files is None:
        files = []
        for directory in directories:
            files.extend(sorted((root / directory).rglob("*")))
    files = [path for path in files if path.is_file()]
    for name in SCANNED_FILES:
        path = root / name
        if path.exists():
            files.append(path)
    excluded = GENERATED_FILES | VENDORED_FILES
    return [path for path in files if posix_path(path) not in excluded]


def scan_file(path):
    suffix = path.suffix.lower()
    try:
        with path.open("r", encoding="utf-8", newline="") as source_file:
            source = source_file.read()
    except UnicodeDecodeError:
        with path.open("r", encoding="utf-8", errors="replace", newline="") as source_file:
            source = source_file.read()
    return scan_file_source(path, source)


def scan_file_source(path, source):
    suffix = path.suffix.lower()
    if suffix in C_EXTENSIONS:
        return scan_c_like(path, source)
    if suffix in XML_EXTENSIONS:
        return scan_xml(path, source)
    if suffix == ".py":
        return scan_python(path, source)
    if suffix == ".ps1":
        return scan_powershell(path, source)
    if suffix == ".sh":
        return scan_shell(path, source)
    if suffix == ".cmake" or path.name == "CMakeLists.txt":
        return scan_cmake(path, source)
    if suffix == ".gdb":
        return scan_hash_lines(path, source, quote_characters='"')
    if suffix in HASH_LINE_EXTENSIONS or path.name in HASH_LINE_NAMES:
        return scan_hash_lines(path, source, shell_word_rules=True, multiline_quotes=False)
    return []


def scan_tree(root):
    comments = []
    for path in scanned_files(root):
        comments.extend(scan_file(path))
    return sorted(comments, key=lambda comment: (comment.path, comment.line, comment.column, comment.kind))


def baseline_data(comments):
    files = {}
    for comment in comments:
        entry = files.setdefault(comment.path, {})
        entry[comment.fingerprint] = entry.get(comment.fingerprint, 0) + 1
    return {
        "version": 1,
        "files": {path: {"comments": files[path]} for path in sorted(files)},
    }


def load_baseline(path):
    if not path.exists():
        return {"version": 1, "files": {}}
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("version") != 1 or not isinstance(data.get("files"), dict):
        raise RuntimeError(f"Unsupported comment baseline format in {path}")
    return data


def check_comments(comments, baseline):
    failures = []
    remaining_files = copy.deepcopy(baseline["files"])
    for comment in comments:
        allowed = remaining_files.get(comment.path, {}).get("comments", {})
        remaining = allowed.get(comment.fingerprint, 0)
        if remaining > 0:
            allowed[comment.fingerprint] = remaining - 1
        else:
            failures.append(comment)
    return failures


def full_comment_lines(comments, root):
    by_path = {}
    for comment in comments:
        by_path.setdefault(comment.path, []).append(comment)
    count = 0
    for relative, entries in by_path.items():
        with (root / relative).open("r", encoding="utf-8", errors="replace", newline="") as source_file:
            source_lines = source_file.read().splitlines()
        covered = set()
        for comment in entries:
            if len(source_lines) < comment.end_line:
                continue
            first_before = source_lines[comment.line - 1][:comment.column].strip()
            last_after = source_lines[comment.end_line - 1][comment.end_column:].strip()
            if first_before or last_after:
                continue
            for line in range(comment.line, comment.end_line + 1):
                covered.add(line)
        count += len(covered)
    return count


def write_baseline(path, comments):
    data = baseline_data(comments)
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, default=BASELINE)
    parser.add_argument("--write-baseline", action="store_true")
    parser.add_argument("--inventory", action="store_true")
    parser.add_argument("--summary", action="store_true")
    args = parser.parse_args()
    try:
        comments = scan_tree(ROOT)
    except ScanError as error:
        print(f"Comment scan failed: {error}", file=sys.stderr)
        return 2
    if args.inventory:
        print(json.dumps([comment.inventory() for comment in comments], indent=2))
        return 0
    if args.summary:
        print(json.dumps({
            "comment_count": len(comments),
            "comment_full_lines": full_comment_lines(comments, ROOT),
            "files_with_comments": len({comment.path for comment in comments}),
        }, indent=2))
        return 0
    if args.write_baseline:
        write_baseline(args.baseline, comments)
        print(f"Wrote {len(comments)} comment fingerprints to {args.baseline}")
        return 0
    baseline = load_baseline(args.baseline)
    failures = check_comments(comments, baseline)
    if failures:
        print("New or edited comments are not allowed:", file=sys.stderr)
        for comment in failures:
            compact = " ".join(comment.text.split())
            print(f"{comment.path}:{comment.line}:{comment.column + 1}: {compact[:140]}", file=sys.stderr)
        return 1
    print(f"Comment ratchet passed: {len(comments)} existing comments are baselined.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
