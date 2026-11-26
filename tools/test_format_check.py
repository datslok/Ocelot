"""Tests of tools/format_check.py, the check that every C++ file of ours matches .clang-format.

Run from the repo root: python -I tools/test_format_check.py (docs/architecture/format-check.md)
"""

import contextlib
import io
import shutil
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import format_check  # noqa: E402

REPO_ROOT = TOOLS_FOLDER.parent
FORMATTED = "int answer = 42;\n"
UNFORMATTED = "int   answer=42 ;\n"


class WhichFiles(unittest.TestCase):
    ROOT = Path("E:/Code/Browser")

    # Our .h and .cpp files are formatted; docs, scripts, build output, others' code and files elsewhere are not.
    def test_which_files(self):
        for path in ["src/base/utf8.cpp", "src/base/utf8.h", "tests/test.h", "src/app/main.cpp"]:
            self.assertTrue(format_check.wants_format(self.ROOT / path, self.ROOT), path)
        for path in ["README.md", "tools/hooks/claude_hooks.py", "build/debug/x.cpp", "external/boringssl/a.cpp",
                     "src/base/utf8.cpp.orig", "CMakeLists.txt"]:
            self.assertFalse(format_check.wants_format(self.ROOT / path, self.ROOT), path)
        self.assertFalse(format_check.wants_format(Path("C:/elsewhere/src/a.cpp"), self.ROOT))


# Each test builds a small repo with the project's .clang-format: {relative path: text}.
class Check(unittest.TestCase):
    def repo(self, files):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        shutil.copy(REPO_ROOT / ".clang-format", root / ".clang-format")
        for path, text in files.items():
            file = root / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text(text, encoding="utf-8", newline="\n")
        return root

    def test_formatted_files_pass(self):
        root = self.repo({"src/base/a.cpp": FORMATTED, "tests/b.h": FORMATTED})
        self.assertEqual(format_check.unformatted(root), [])

    def test_each_unformatted_file_is_named_once(self):
        root = self.repo({"src/base/a.cpp": UNFORMATTED + UNFORMATTED, "src/base/ok.h": FORMATTED,
                          "tests/b.h": UNFORMATTED})
        problems = format_check.unformatted(root)
        self.assertEqual(len(problems), 2, problems)
        self.assertIn("src/base/a.cpp", problems[0])
        self.assertIn("tests/b.h", problems[1])

    # clang-format quotes the lines it would change, in UTF-8. Read in Windows' codepage, a byte it has no character
    # for (0x81 in U+0E01's E0 B8 81) stopped the check.
    def test_unformatted_file_beyond_latin_is_named(self):
        root = self.repo({"benchmarks/a.cpp": 'const char16_t* thai = u"ก";      int x=1;\n'})
        problems = format_check.unformatted(root)
        self.assertEqual(len(problems), 1, problems)
        self.assertIn("benchmarks/a.cpp", problems[0])

    def test_files_not_ours_to_format_are_skipped(self):
        root = self.repo({"build/debug/x.cpp": UNFORMATTED, "external/lib/y.cpp": UNFORMATTED,
                          "tools/z.py": UNFORMATTED})
        self.assertEqual(format_check.unformatted(root), [])

    def test_files_past_one_batch_are_all_checked(self):
        files = {f"src/base/f{number:04}.cpp": FORMATTED for number in range(format_check.FILES_PER_RUN)}
        files["src/base/last.cpp"] = UNFORMATTED
        problems = format_check.unformatted(self.repo(files))
        self.assertEqual(len(problems), 1, problems)

    def test_a_missing_clang_format_is_a_problem(self):
        root = self.repo({"src/base/a.cpp": FORMATTED})
        with unittest.mock.patch.object(format_check, "clang_format", return_value=None):
            problems = format_check.unformatted(root)
        self.assertEqual(len(problems), 1, problems)
        self.assertIn("clang-format was not found", problems[0])

    # A clang-format that fails without naming a file (a bad .clang-format, a crash) fails the check, never passes it.
    def test_a_failing_clang_format_is_a_problem(self):
        root = self.repo({"src/base/a.cpp": FORMATTED})
        failed = format_check.subprocess.CompletedProcess(args=[], returncode=1, stdout="", stderr="bad style\n")
        with unittest.mock.patch.object(format_check.subprocess, "run", return_value=failed):
            problems = format_check.unformatted(root)
        self.assertEqual(len(problems), 1, problems)
        self.assertIn("bad style", problems[0])

    def test_main_fails_on_a_problem_and_prints_it(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.assertEqual(format_check.main(self.repo({"src/a.cpp": UNFORMATTED})), 1)
            self.assertEqual(format_check.main(self.repo({"src/a.cpp": FORMATTED})), 0)
        self.assertIn("src/a.cpp", output.getvalue())


if __name__ == "__main__":
    # The report on stdout: PowerShell 5.1 wraps a program's stderr in error records, which clutter the suite's log.
    unittest.main(testRunner=unittest.TextTestRunner(stream=sys.stdout))
