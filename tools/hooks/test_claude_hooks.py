"""Tests of tools/hooks/claude_hooks.py, the checks Claude Code runs around Claude's tool calls.

Run from the repo root: python -I tools/hooks/test_claude_hooks.py (docs/architecture/hooks.md)
"""

import io
import json
import subprocess
import sys
import unittest
import unittest.mock
from pathlib import Path

HOOKS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(HOOKS_FOLDER))

import claude_hooks  # noqa: E402

SCRIPT = HOOKS_FOLDER / "claude_hooks.py"


# Runs the hook script as Claude Code does: the check's name as argument, the event as JSON on stdin.
def run_hook(check, event):
    return subprocess.run([sys.executable, "-I", str(SCRIPT), check], input=json.dumps(event), capture_output=True,
                          text=True, encoding="utf-8", timeout=60)


class ReadingTheEvent(unittest.TestCase):
    # PowerShell pipes put a byte-order mark before the JSON; a hook that crashed on it would let every call through.
    def test_byte_order_mark_is_skipped(self):
        event = {"tool_name": "Bash", "tool_input": {"command": "ls"}}
        stream = io.BytesIO(b"\xef\xbb\xbf" + json.dumps(event).encode("utf-8"))
        self.assertEqual(claude_hooks.read_event(stream), event)

    # Some events come with nothing on stdin.
    def test_empty_input_is_an_empty_event(self):
        self.assertEqual(claude_hooks.read_event(io.BytesIO(b"")), {})


class Answers(unittest.TestCase):
    # A block exits 2 with the reason on stderr, which Claude Code shows to Claude.
    def test_block_exits_2(self):
        with self.assertRaises(SystemExit) as stop:
            with unittest.mock.patch("sys.stderr", new_callable=io.StringIO) as stderr:
                claude_hooks.block("no")
        self.assertEqual((stop.exception.code, stderr.getvalue()), (2, "no\n"))

    # A question goes to the user through the permission JSON.
    def test_ask_is_a_permission_question(self):
        with unittest.mock.patch("sys.stdout", new_callable=io.StringIO) as stdout:
            claude_hooks.ask("slow")
        decision = json.loads(stdout.getvalue())["hookSpecificOutput"]
        self.assertEqual((decision["hookEventName"], decision["permissionDecision"],
                          decision["permissionDecisionReason"]), ("PreToolUse", "ask", "slow"))

    # A reminder reaches both Claude (additionalContext) and the user (systemMessage).
    def test_remind_reaches_both(self):
        with unittest.mock.patch("sys.stdout", new_callable=io.StringIO) as stdout:
            claude_hooks.remind("docs")
        answer = json.loads(stdout.getvalue())
        self.assertEqual((answer["systemMessage"], answer["hookSpecificOutput"]["additionalContext"]), ("docs", "docs"))


class SplittingCommands(unittest.TestCase):
    # Each program a line runs, by its bare name, after PowerShell's & and bash's VAR=value.
    def test_programs(self):
        line = ('$env:PATH = "C:\\msys64\\ucrt64\\bin;" + $env:PATH; & "build/release/ocelot.exe" --headless a.html '
                "&& CXX=g++ C:\\msys64\\ucrt64\\bin\\Ninja.EXE -C build/debug | tail")
        self.assertEqual([command.program for command in claude_hooks.commands_run(line)],
                         ["$env:path", "ocelot", "ninja", "tail"])

    # A ; or | inside quotes is part of a message, not a break between commands; heredoc bodies run nothing.
    def test_quotes_and_heredocs(self):
        line = "git commit -m \"x; ninja test262 | y\"\ncat > a.txt <<'EOF'\nninja wpt\nEOF\necho done"
        self.assertEqual([command.program for command in claude_hooks.commands_run(line)], ["git", "cat", "echo"])

    # Quoted text is emptied in the words but kept in the text, where a flag may hide.
    def test_quoted_text(self):
        command = claude_hooks.commands_run('cmake -DCMAKE_CXX_FLAGS="-O2 -DNDEBUG" ..')[0]
        self.assertEqual(command.words, ["cmake", '-DCMAKE_CXX_FLAGS=""', ".."])
        self.assertEqual(command.text, 'cmake -DCMAKE_CXX_FLAGS="-O2 -DNDEBUG" ..')


class ForbiddenFlags(unittest.TestCase):
    # -DNDEBUG removes the asserts the tests rely on; -ffast-math and -Ofast change floating-point results.
    def test_flags_in_builds_are_blocked(self):
        for line in ['cmake --preset release -DCMAKE_CXX_FLAGS="-O2 -DNDEBUG"', "g++ -ffast-math -c a.cpp",
                     "cmake -B build -D CMAKE_CXX_FLAGS=-Ofast", '$env:CXXFLAGS = "-ffast-math"; cmake --preset debug',
                     "CXXFLAGS=-ffast-math ninja -C build/debug", "clang++ -D NDEBUG x.cpp"]:
            self.assertIsNotNone(claude_hooks.forbidden_flags(line), line)

    # Searching for the flags, or writing about them, is not building with them.
    def test_mentions_pass(self):
        for line in ['grep -n -E "NDEBUG|fast-math" CMakePresets.json', "ninja -C build/release",
                     'git commit -m "never -ffast-math; cmake stays clean"', 'git log --grep "-DNDEBUG"']:
            self.assertIsNone(claude_hooks.forbidden_flags(line), line)

    # Build files: a flag in their text is blocked, in a CMake comment it is not; other files may name the flags.
    def test_build_files(self):
        self.assertIsNotNone(claude_hooks.forbidden_flags_in_build_file(
            "E:/r/CMakePresets.json", '"CMAKE_CXX_FLAGS_RELEASE": "-O2 -DNDEBUG"'))
        self.assertIsNotNone(claude_hooks.forbidden_flags_in_build_file(
            "E:/r/src/base/CMakeLists.txt", "target_compile_options(base PRIVATE -ffast-math)\n"))
        self.assertIsNotNone(claude_hooks.forbidden_flags_in_build_file("E:/r/cmake/flags.cmake", "-Ofast\n"))
        self.assertIsNone(claude_hooks.forbidden_flags_in_build_file(
            "E:/r/CMakeLists.txt", "# Never -DNDEBUG or -ffast-math (they break the tests).\n"))
        self.assertIsNone(claude_hooks.forbidden_flags_in_build_file("E:/r/docs/a.md", "Never -ffast-math.\n"))


class SlowRuns(unittest.TestCase):
    # The slow suites and saving references ask the user first, however they are built.
    def test_slow_targets_ask(self):
        for line in ["ninja -C build/release test262", "ninja -C build/release wpt", "ninja reftest-save",
                     "cmake --build build/release --target test262",
                     '$env:PATH = "C:\\msys64\\ucrt64\\bin;" + $env:PATH; ninja -C build/release wpt']:
            self.assertIsNotNone(claude_hooks.slow_run(line), line)

    # The routine builds, and text that only names the slow targets, pass.
    def test_routine_passes(self):
        for line in ["ninja -C build/release", "ninja -C build/debug run", "powershell -File tools/visible_tests.ps1",
                     'git commit -m "ninja test262 later"', "grep -rn test262 docs", "ninja -C build/wpt-notes"]:
            self.assertIsNone(claude_hooks.slow_run(line), line)


class MainBranch(unittest.TestCase):
    # Every commit straight onto main skips the branch flow, docs-only ones too (CLAUDE.md rule 14).
    def test_commit_on_main_is_blocked(self):
        for line in ['git commit -m "x"', "git add -A && git commit -q -F msg.txt", "git -C E:/Code/Browser commit",
                     'git -c user.name=x commit -m "y"']:
            self.assertIsNotNone(claude_hooks.main_branch_problem(line, "main", False), line)

    # Finishing a merge (after resolving conflicts) commits on main legitimately.
    def test_commit_finishing_a_merge_passes(self):
        self.assertIsNone(claude_hooks.main_branch_problem("git commit --no-edit", "main", True))

    # Feature branches commit freely; commands that only mention a commit pass.
    def test_other_commands_pass(self):
        self.assertIsNone(claude_hooks.main_branch_problem('git commit -m "x"', "claude-hooks", False))
        self.assertIsNone(claude_hooks.main_branch_problem('git log --grep "commit"', "main", False))
        self.assertIsNone(claude_hooks.main_branch_problem("git show HEAD:commit.txt", "main", False))

    # Merges into main keep the branch visible in history; stopping a merge is not a merge.
    def test_merges(self):
        self.assertIsNotNone(claude_hooks.main_branch_problem("git merge claude-hooks", "main", False))
        self.assertIsNotNone(claude_hooks.main_branch_problem("git merge --ff-only claude-hooks", "main", False))
        self.assertIsNone(claude_hooks.main_branch_problem("git merge --no-ff claude-hooks -F m.txt", "main", False))
        self.assertIsNone(claude_hooks.main_branch_problem("git merge --abort", "main", True))
        self.assertIsNone(claude_hooks.main_branch_problem("git merge main", "claude-hooks", False))


class EndToEnd(unittest.TestCase):
    # A routine command passes silently: exit 0, nothing on stdout.
    def test_routine_command_passes(self):
        result = run_hook("commands", {"tool_name": "Bash", "tool_input": {"command": "ninja -C build/debug"}})
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))

    # A forbidden flag blocks the command: exit 2, the reason on stderr.
    def test_forbidden_flag_blocks(self):
        result = run_hook("commands", {"tool_name": "PowerShell", "tool_input": {"command": "g++ -ffast-math a.cpp"}})
        self.assertEqual(result.returncode, 2)
        self.assertIn("-ffast-math", result.stderr)

    # A slow run asks the user through the permission JSON.
    def test_slow_run_asks(self):
        result = run_hook("commands", {"tool_name": "Bash", "tool_input": {"command": "ninja -C build/release wpt"}})
        self.assertEqual(result.returncode, 0)
        self.assertEqual(json.loads(result.stdout)["hookSpecificOutput"]["permissionDecision"], "ask")

    # An edit writing a forbidden flag into a build file is blocked.
    def test_build_file_edit_blocks(self):
        event = {"tool_name": "Edit", "tool_input": {"file_path": "E:/r/CMakePresets.json", "old_string": "-O2",
                                                     "new_string": "-O2 -DNDEBUG"}}
        result = run_hook("build-files", event)
        self.assertEqual(result.returncode, 2)
        self.assertIn("CMakePresets.json", result.stderr)


if __name__ == "__main__":
    # The report on stdout: PowerShell 5.1 wraps a program's stderr in error records, which clutter the suite's log.
    unittest.main(testRunner=unittest.TextTestRunner(stream=sys.stdout, verbosity=1))
