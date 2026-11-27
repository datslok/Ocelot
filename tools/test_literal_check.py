"""Tests of tools/literal_check.py, the check that no C++ literal of ours holds a character beyond ASCII.

Run from the repo root: python -I tools/test_literal_check.py (docs/architecture/literal-check.md)
"""

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import literal_check  # noqa: E402

# Characters built from their numbers, so this file shows what each is: a tool writing it could turn an escape into
# the character itself.
LINE_SEPARATOR = chr(0x2028)
DIVISION = chr(0xF7)
BACKSLASH = chr(0x5C)


# The (line, column, code point) of each problem in text.
def found(text):
    return [(problem.line, problem.column, problem.code_point) for problem in literal_check.literal_problems(text)]


class Literals(unittest.TestCase):
    # A character beyond ASCII is found in every kind of literal, with its place.
    def test_kinds(self):
        self.assertEqual(found(f'auto a = "x{DIVISION}";'), [(1, 12, 0xF7)])
        self.assertEqual(found(f'auto a = u"{LINE_SEPARATOR}";'), [(1, 12, 0x2028)])
        self.assertEqual(found(f"auto a = u8'{DIVISION}';"), [(1, 13, 0xF7)])
        self.assertEqual(found(f'int a;\nauto b = R"x(\n{DIVISION})x";'), [(3, 1, 0xF7)])
        self.assertEqual(found(f'auto a = u8R"({DIVISION})";'), [(1, 15, 0xF7)])

    # Escapes and plain ASCII pass; the escape is how a character beyond ASCII is written.
    def test_escapes_pass(self):
        self.assertEqual(found(f'auto a = u"{BACKSLASH}u2028"; auto b = "{BACKSLASH}xC3{BACKSLASH}xB7";'), [])
        self.assertEqual(found(f'auto a = "{BACKSLASH}"{DIVISION}";'), [(1, 13, 0xF7)])
        self.assertEqual(found(f"auto a = '{BACKSLASH}''; auto b = \"{DIVISION}\";"), [(1, 26, 0xF7)])

    # Comments may hold any character, and a literal's quote inside a comment starts nothing.
    def test_comments_pass(self):
        self.assertEqual(found(f'// "{DIVISION}" ' + "it's\nint a;"), [])
        self.assertEqual(found(f'/* "{DIVISION}\n {DIVISION} */ int a;'), [])
        self.assertEqual(found(f'// spliced {BACKSLASH}\n "{DIVISION}"\nauto a = "{DIVISION}";'), [(3, 11, 0xF7)])
        self.assertEqual(found(f'auto a = "// {DIVISION}";'), [(1, 14, 0xF7)])
        self.assertEqual(found(f'int a = 1 /* x *// 2; auto b = "{DIVISION}";'), [(1, 33, 0xF7)])

    # A ' inside a number is a digit separator, so what follows is code, not a character literal.
    def test_digit_separators(self):
        self.assertEqual(found(f'int a = 1\'000\'000; auto b = "{DIVISION}";'), [(1, 30, 0xF7)])
        self.assertEqual(found(f"double a = 0x1'F.5'0; auto b = \"{DIVISION}\";"), [(1, 33, 0xF7)])
        self.assertEqual(found(f"int a = 1'0; // {DIVISION}'"), [])
        self.assertEqual(found(f"double a = .5'0; auto b = \"{DIVISION}\";"), [(1, 28, 0xF7)])

    # A raw string ends only at its own delimiter: a )" inside it does not end it.
    def test_raw_delimiters(self):
        self.assertEqual(found(f'auto a = R"x()"{DIVISION})x";'), [(1, 16, 0xF7)])
        self.assertEqual(found(f'auto a = BR"(" ; // {DIVISION}'), [])

    # A literal cut short at its line's end stops there, so the next line is read as code again.
    def test_unclosed_literal(self):
        self.assertEqual(found(f'auto a = "x\n// {DIVISION}'), [])


class Check(unittest.TestCase):
    def repo(self, files):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        for path, text in files.items():
            file = root / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text(text, encoding="utf-8", newline="\n")
        return root

    # Each problem is printed with its path, line and column; only src/ and tests/ are read, so benchmarks keep their
    # sample texts and build output costs nothing.
    def test_problems_printed(self):
        root = self.repo({"src/a.cpp": f'auto a = u"{LINE_SEPARATOR}";\n', "src/b.h": "int b;\n",
                          "tests/e.cpp": f"auto e = U'{DIVISION}';\n", "benchmarks/f.cpp": f'auto f = "{DIVISION}";\n',
                          "build/debug/c.cpp": f'auto c = "{DIVISION}";\n', "tools/d.py": f'd = "{DIVISION}"\n'})
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = literal_check.main(root)
        self.assertEqual((code, output.getvalue()),
                         (1, "literal: src/a.cpp:1:12: U+2028 inside a literal: write it as an escape\n"
                             "literal: tests/e.cpp:1:12: U+00F7 inside a literal: write it as an escape\n"))

    def test_clean_repo_passes(self):
        root = self.repo({"src/a.cpp": f'// {DIVISION}\nauto a = "a";\n'})
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(literal_check.main(root), 0)


if __name__ == "__main__":
    unittest.main()
