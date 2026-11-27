"""Checks that no C++ string or character literal in src/ or tests/ holds a character beyond ASCII (docs/architecture/literal-check.md).

Run from the repo root: python -I tools/literal_check.py. Prints each such character and exits 1 if there are any.
Characters beyond ASCII are written as escapes, so none hides (U+2028 looks like a space) and the bytes a narrow
literal holds never depend on the compiler's execution character set. Comments may hold any character.
"""

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# The format check's C++ files of ours: one home for which files they are. -I leaves this folder off the path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from format_check import formatted_files  # noqa: E402

# What may come right before a raw string's quote: R with its encoding prefix (u8R"x(...)x").
RAW_PREFIXES = {"R", "u8R", "uR", "UR", "LR"}

# The characters of an identifier or a number (a pp-number keeps its digit separators), read back from a quote to find
# its prefix or a digit separator.
WORD_CHARACTER = re.compile(r"[A-Za-z0-9_.']")

# The folders whose C++ files are checked.
CHECKED_FOLDERS = ("src/", "tests/")

# A number's start ([lex.ppnumber]): a digit, or a dot and a digit.
NUMBER_START = re.compile(r"\.?[0-9]")


@dataclass
class Problem:
    line: int
    column: int
    code_point: int


# The line and column (both from 1, the column in characters) of an index into text.
def place(text, index):
    line_start = text.rfind("\n", 0, index) + 1
    return text.count("\n", 0, index) + 1, index - line_start + 1


# The word (identifier or number) ending right before index.
def word_before(text, index):
    start = index
    while start > 0 and WORD_CHARACTER.match(text[start - 1]):
        start -= 1
    return text[start:index]


# Where a comment starting at index ends: past its newline for //, past */ for /*. A // comment's line goes on past a
# backslash before the newline, as translation phase 2 splices lines before comments are found.
def comment_end(text, index):
    if text.startswith("/*", index):
        end = text.find("*/", index + 2)
        return len(text) if end < 0 else end + 2
    end = index
    while True:
        end = text.find("\n", end)
        if end < 0:
            return len(text)
        if text[end - 1] != "\\" and text[end - 2:end] != "\\\r":
            return end + 1
        end += 1


# Where a quoted literal starting at its quote index ends: past the closing quote, escapes skipped; a literal cut
# short by its line's end stops there, as the compiler would refuse it anyway.
def quoted_end(text, index):
    quote = text[index]
    end = index + 1
    while end < len(text) and text[end] not in (quote, "\n"):
        end += 2 if text[end] == "\\" else 1
    return min(end + 1, len(text))


# Where a raw string starting at its quote index ends: past )delimiter" ([lex.string], the delimiter up to the "(").
def raw_end(text, index):
    open_parenthesis = text.find("(", index)
    if open_parenthesis < 0:
        return len(text)
    closing = ")" + text[index + 1:open_parenthesis] + '"'
    end = text.find(closing, open_parenthesis)
    return len(text) if end < 0 else end + len(closing)


# Where a literal starting at index ends, or None when the character there starts none: a ' after a number is a digit
# separator (1'000), not a character literal.
def literal_end(text, index):
    before = word_before(text, index)
    if text[index] == '"':
        return raw_end(text, index) if before in RAW_PREFIXES else quoted_end(text, index)
    if text[index] == "'" and not NUMBER_START.match(before):
        return quoted_end(text, index)
    return None


# The first character beyond ASCII of each string or character literal of C++ text that has one, in order.
def literal_problems(text):
    problems = []
    index = 0
    while index < len(text):
        if text.startswith(("//", "/*"), index):
            index = comment_end(text, index)
            continue
        end = literal_end(text, index) if text[index] in "\"'" else None
        if end is None:
            index += 1
            continue
        beyond = next((inside for inside in range(index, end) if ord(text[inside]) > 0x7F), None)
        if beyond is not None:
            problems.append(Problem(*place(text, beyond), ord(text[beyond])))
        index = end
    return problems


# One problem's line: "literal: src/a.cpp:3:12: U+2028 inside a literal: write it as an escape".
def describe(path, problem):
    return (f"literal: {path}:{problem.line}:{problem.column}: U+{problem.code_point:04X} inside a literal: "
            "write it as an escape")


# Each problem in a file, described with the given path.
def file_problems(file, shown_path):
    text = Path(file).read_text(encoding="utf-8", errors="replace")
    return [describe(shown_path, problem) for problem in literal_problems(text)]


# Whether a C++ file of ours is checked: the engine's and the tests'. Benchmarks keep sample texts in many scripts
# readable, as nothing compares their bytes.
def wants_check(relative_path):
    return relative_path.startswith(CHECKED_FOLDERS)


# Every problem in the checked C++ files (the format check's files in src/ and tests/), in path order.
def problems(root):
    found = []
    for path in formatted_files(root):
        if wants_check(path):
            found.extend(file_problems(Path(root) / path, path))
    return found


def main(root):
    found = problems(root)
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(Path(__file__).resolve().parents[1]))
