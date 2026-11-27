"""Tests of tools/hooks/claude_hooks.py, the checks Claude Code runs around Claude's tool calls.

Run from the repo root: python -I tools/hooks/test_claude_hooks.py (docs/architecture/hooks.md)
"""

import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

HOOKS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(HOOKS_FOLDER))

import claude_hooks  # noqa: E402

SCRIPT = HOOKS_FOLDER / "claude_hooks.py"
REPO_ROOT = HOOKS_FOLDER.parents[1]


# Runs the hook script as Claude Code does: the check's name as argument, the event as JSON on stdin, the project's
# root in CLAUDE_PROJECT_DIR when given.
def run_hook(check, event, project=None):
    environment = dict(os.environ, CLAUDE_PROJECT_DIR=str(project)) if project is not None else None
    return subprocess.run([sys.executable, "-I", str(SCRIPT), check], input=json.dumps(event), capture_output=True,
                          text=True, encoding="utf-8", timeout=60, env=environment)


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


class RoadmapLine(unittest.TestCase):
    # Each step's commit ticks or rewrites its roadmap line (CLAUDE.md, Docs): code changed without it is blocked.
    def test_code_without_the_roadmap_is_blocked(self):
        for changed in [["tools/generate_unicode.py"], ["src/unicode/code_point_trie.h", "docs/BUILDLOG.md"],
                        ["tests/CMakeLists.txt"], ["CMakeLists.txt"]]:
            self.assertIsNotNone(claude_hooks.roadmap_problem(changed, "unicode-data", False), changed)

    def test_code_with_the_roadmap_passes(self):
        self.assertIsNone(claude_hooks.roadmap_problem(["tools/x.py", "ROADMAP.md"], "unicode-data", False))

    # Research and docs alone are not a step's code.
    def test_docs_alone_pass(self):
        self.assertIsNone(claude_hooks.roadmap_problem(["docs/research/UNICODE.md"], "unicode-data", False))

    # A merge commit brings others' commits, each of which passed; main has its own check (MainBranch).
    def test_merges_and_main_pass(self):
        self.assertIsNone(claude_hooks.roadmap_problem(["tools/x.py"], "unicode-data", True))
        self.assertIsNone(claude_hooks.roadmap_problem(["tools/x.py"], "main", False))


class VanishedFacts(unittest.TestCase):
    # A doc's facts: backticked names, link targets, numbers with a decimal, two digits or a unit (with it); not bare
    # one-digit counts, and a number inside backticks only as the name it is part of.
    def test_facts(self):
        text = ("Budgets of 8 KB and 120 characters (`LONGEST_ROADMAP_STEP`, `--port 47620`), timers at 1 s, 3 tabs, "
                "0.5 of a frame, [the plan](docs/research/LIGHTWEIGHT.md), https://example.com/a, 16 ms.")
        self.assertEqual(claude_hooks.doc_facts(text),
                         ["`LONGEST_ROADMAP_STEP`", "`--port 47620`", "docs/research/LIGHTWEIGHT.md",
                          "https://example.com/a", "8 KB", "120", "1 s", "0.5", "16 ms"])

    # A fact moved to another doc, or kept reworded around it, is kept; one gone from every doc is named, by the doc
    # it was in. A doc deleted whole loses what no other doc holds.
    def test_vanished(self):
        old = {"docs/architecture/a.md": "Cut at `stillShare` 0.1, 400 px before, 48 B.",
               "docs/architecture/gone.md": "Only here: 17 ms."}
        new = {"docs/architecture/a.md": "Cut at 0.1 (`stillShare`).", "README.md": "It was 400 px."}
        self.assertEqual(claude_hooks.vanished_facts(old, new),
                         [("docs/architecture/a.md", "48 B"), ("docs/architecture/gone.md", "17 ms")])
        self.assertEqual(claude_hooks.vanished_facts(old, {**new, "docs/architecture/c.md": "48 B, 17 ms"}), [])

    # A current doc's fact is kept only by a current doc, while the roadmap's, build log's and research's facts may
    # move anywhere.
    def test_records_keep_only_records(self):
        old = {"docs/architecture/a.md": "Records are 48 B.", "docs/BUILDLOG.md": "Measured 17 ms.",
               "docs/research/X.md": "Chromium uses 64 KB."}
        new = {"docs/architecture/a.md": "Records.", "docs/BUILDLOG.md": "Records went to 48 B.",
               "ROADMAP.md": "17 ms", "docs/architecture/b.md": "64 KB"}
        self.assertEqual(claude_hooks.vanished_facts(old, new), [("docs/architecture/a.md", "48 B")])

    # The reminder names each vanished fact up to a limit, and none when nothing vanished.
    def test_reminder(self):
        self.assertIsNone(claude_hooks.vanished_reminder([]))
        self.assertIn("docs/a.md: 48 B", claude_hooks.vanished_reminder([("docs/a.md", "48 B")]))
        many = claude_hooks.vanished_reminder([("docs/a.md", f"{n} ms") for n in range(10, 50)])
        self.assertIn("(and 10 more)", many)
        self.assertNotIn("45 ms", many)


class DocsReminder(unittest.TestCase):
    COVERING = {"src/base/": "docs/architecture/base.md", "src/base/utf8/": "docs/architecture/utf8.md",
                "tools/hooks/": "docs/architecture/hooks.md", ".claude/settings.json": "docs/architecture/hooks.md",
                "CMakeLists.txt": "docs/architecture/build.md"}

    # Changed code whose architecture file did not change is named with that file; the longest prefix wins.
    def test_stale_doc_is_named(self):
        reminder = claude_hooks.docs_reminder(["src/base/utf8/decode.cpp", "CMakeLists.txt"], self.COVERING)
        self.assertIn("src/base/utf8/decode.cpp changed; docs/architecture/utf8.md did not", reminder)
        self.assertIn("CMakeLists.txt changed; docs/architecture/build.md did not", reminder)

    # Changed code whose doc changed too, docs themselves and files outside the code pass.
    def test_described_changes_pass(self):
        self.assertIsNone(claude_hooks.docs_reminder(
            [".claude/settings.json", "tools/hooks/claude_hooks.py", "docs/architecture/hooks.md", "ROADMAP.md",
             ".gitignore", "src/base/CLAUDE.md"], self.COVERING))

    # Code no Covers: line claims is named, so it gets a home.
    def test_uncovered_code_is_named(self):
        reminder = claude_hooks.docs_reminder(["src/net/url.cpp"], self.COVERING)
        self.assertIn("src/net/url.cpp changed; no docs/architecture file's Covers: line claims it", reminder)


class Formatting(unittest.TestCase):
    # Which files are ours to format is tested with the format check (tools/test_format_check.py).

    # The hook formats a written file with the project's .clang-format, the project found from CLAUDE_PROJECT_DIR,
    # not from the shell's folder (a cd into src leaves the shell there).
    def test_format_hook(self):
        with tempfile.TemporaryDirectory() as folder:
            shutil.copy(REPO_ROOT / ".clang-format", Path(folder) / ".clang-format")
            source = Path(folder) / "src" / "a.cpp"
            source.parent.mkdir()
            source.write_bytes(b"int f(int a){if(a) return 1; return 2;}\n")
            event = {"tool_name": "Write", "cwd": str(source.parent), "tool_input": {"file_path": str(source)}}
            result = run_hook("format", event, project=folder)
            self.assertEqual((result.returncode, result.stderr), (0, ""))
            self.assertEqual(source.read_bytes(),
                             b"int f(int a) {\n    if (a) {\n        return 1;\n    }\n    return 2;\n}\n")

    # A literal holding a character beyond ASCII is named to Claude after formatting; one in a comment passes. Which
    # literals count is tested with the literal check (tools/test_literal_check.py).
    def test_literal_hook(self):
        with tempfile.TemporaryDirectory() as folder:
            shutil.copy(REPO_ROOT / ".clang-format", Path(folder) / ".clang-format")
            source = Path(folder) / "tests" / "a.cpp"
            source.parent.mkdir()
            division = chr(0xF7)
            source.write_text(f'// {division}\nauto a = "{division}";\n', encoding="utf-8", newline="\n")
            event = {"tool_name": "Write", "cwd": folder, "tool_input": {"file_path": str(source)}}
            result = run_hook("format", event, project=folder)
            self.assertEqual((result.returncode, result.stderr.strip()),
                             (2, "literal: tests/a.cpp:2:11: U+00F7 inside a literal: write it as an escape"))
            source.write_text(f"// {division}\nauto a = 1;\n", encoding="utf-8", newline="\n")
            self.assertEqual(run_hook("format", event, project=folder).returncode, 0)


class LeftoverCopies(unittest.TestCase):
    # Claude's copies carry --pipe claude, or a pipe named claude-something to run several; the user's never do.
    def test_only_claudes_copies_count(self):
        processes = [(10, '"build/release/ocelot.exe" --pipe claude'), (11, "build/release/ocelot.exe"),
                     (12, "build\\ocelot.exe --pipe main"), (13, None), (14, "ocelot.exe --set a=b --pipe  claude-2"),
                     (15, "ocelot.exe --pipe claudette-x"), (16, "ocelot.exe --pipe myclaude")]
        self.assertEqual(claude_hooks.claudes_copies(processes), [10, 14])

    # The process listing finds a live process by its command line: a stand-in named as the check asks.
    def test_process_listing(self):
        sleeper = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)", "--pipe", "claude"])
        try:
            found = claude_hooks.processes_named(Path(sys.executable).name)
            self.assertIn(sleeper.pid, claude_hooks.claudes_copies(found))
        finally:
            sleeper.kill()
            sleeper.wait()

    # With no copy running, the turn ends: exit 0, nothing printed.
    def test_no_copies_pass(self):
        result = run_hook("copies", {"hook_event_name": "Stop"})
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))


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
