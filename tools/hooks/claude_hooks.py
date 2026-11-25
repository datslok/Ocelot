"""Checks Claude Code runs around Claude's tool calls, so CLAUDE.md's hard rules a script can check are checked.

Registered in .claude/settings.json; how each works: docs/architecture/hooks.md; tested by
tools/hooks/test_claude_hooks.py.
Usage: python -I tools/hooks/claude_hooks.py <check>, with the hook event as JSON on stdin.
Exit code 2 blocks the call and shows stderr to Claude; asking the user or reminding Claude is JSON on stdout.
"""

import json
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]

# Flags that break the tests (CLAUDE.md rule 3): -DNDEBUG removes the asserts, -ffast-math changes floating-point
# results, and -Ofast turns -ffast-math on.
FORBIDDEN_FLAG = re.compile(r"-D\s*NDEBUG\b|-ffast-math\b|-Ofast\b")

# Programs that build: only in them, or in a flags variable, is a forbidden flag a problem (a search is fine).
BUILDERS = {"cmake", "ninja", "make", "g++", "gcc", "c++", "cc", "clang", "clang++"}
SETS_FLAGS = re.compile(r"FLAGS\w*\s*=")

# Build files whose text must not hold a forbidden flag, and the ones whose comments start with #.
BUILD_FILE = re.compile(r"(^CMakeLists\.txt|^CMakePresets\.json|\.cmake)$")
HASH_COMMENTS = re.compile(r"(^CMakeLists\.txt|\.cmake)$")

# Build targets that take long: run only when the user asks (CLAUDE.md's build table).
SLOW_TARGET = re.compile(r"test262|wpt|reftest-save")

# A heredoc's body (the text a script feeds a program), from its << line to its closing word.
HEREDOC = re.compile(r"<<-?\s*['\"]?(\w+)['\"]?[^\n]*\n.*?\n\1\s*(\n|$)", re.DOTALL)

# Quoted text: a message, a string or a quoted path.
QUOTED = re.compile(r"\"[^\"]*\"|'[^']*'")

# Where one command ends and the next starts.
COMMAND_BREAK = re.compile(r"&&|\|\||[;|\n]")

# Words before a command's program: PowerShell's call operator and bash's VAR=value.
BEFORE_PROGRAM = re.compile(r"^(&|\w+=\S*)$")

# git options that take the next word as their value.
GIT_OPTIONS_WITH_VALUE = {"-C", "-c", "--git-dir", "--work-tree"}


# One program a command line runs. words: its words with quoted text emptied, so a quoted message says nothing about
# what runs; text: its original text, quotes included, where a flag may hide (CXXFLAGS="-O2 -DNDEBUG").
@dataclass
class Command:
    program: str
    words: list
    text: str


# The programs a command line runs, heredoc bodies left out. Quoted text is masked while splitting, so a ; inside a
# commit message does not start a command.
def commands_run(command_line):
    quoted = []

    def mask(match):
        quoted.append(match.group(0))
        return f"\x00{len(quoted) - 1}\x00"

    def unmask(text):
        return re.sub(r"\x00(\d+)\x00", lambda match: quoted[int(match.group(1))], text)

    masked_line = QUOTED.sub(mask, HEREDOC.sub("\n", command_line))
    commands = []
    for part in COMMAND_BREAK.split(masked_line):
        masked_words = part.split()
        while masked_words and BEFORE_PROGRAM.match(masked_words[0]):
            masked_words.pop(0)
        if not masked_words:
            continue
        # The program's name from its original word: a quoted path names a program, not a message.
        words = [re.sub(r"\x00\d+\x00", '""', word) for word in masked_words]
        commands.append(Command(program=program_name(unmask(masked_words[0])), words=words, text=unmask(part).strip()))
    return commands


# A program's bare name, lower case: build/release/ocelot.exe and "C:\x\Ninja.EXE" become ocelot and ninja.
def program_name(word):
    name = word.strip("\"'").replace("\\", "/").rsplit("/", 1)[-1].lower()
    return name[:-4] if name.endswith(".exe") else name


# Why a command line must not run, or None: a build with a flag that breaks the tests.
def forbidden_flags(command_line):
    for command in commands_run(command_line):
        flag = FORBIDDEN_FLAG.search(command.text)
        builds = command.program in BUILDERS or SETS_FLAGS.search(" ".join(command.words))
        if flag is not None and builds:
            return (f"{flag.group(0)} is never used here (CLAUDE.md rule 3): the tests rely on asserts and exact "
                    f"floating point.")
    return None


# Why text must not be written to a file, or None: a forbidden flag in a build file, outside a comment.
def forbidden_flags_in_build_file(path, text):
    name = Path(path).name
    if not BUILD_FILE.search(name):
        return None
    for line in text.splitlines():
        code = line.split("#", 1)[0] if HASH_COMMENTS.search(name) else line
        flag = FORBIDDEN_FLAG.search(code)
        if flag is not None:
            return f"{flag.group(0)} in {name} is never allowed (CLAUDE.md rule 3)."
    return None


# Why a command line needs the user's go first, or None for a routine one.
def slow_run(command_line):
    for command in commands_run(command_line):
        if command.program in BUILDERS and any(SLOW_TARGET.fullmatch(word) for word in command.words[1:]):
            return f"'{command.text}' is a slow suite or saves references: the user asks for these themselves."
    return None


# git's subcommand (commit, merge) and the words after it, or None when the command is not git.
def git_subcommand(command):
    if command.program != "git":
        return None
    words = command.words[1:]
    while words and words[0].startswith("-"):
        words = words[2:] if words[0] in GIT_OPTIONS_WITH_VALUE else words[1:]
    return (words[0], words[1:]) if words else None


# The git subcommands a command line runs, with their words.
def git_subcommands(command_line):
    found = [git_subcommand(command) for command in commands_run(command_line)]
    return [subcommand for subcommand in found if subcommand is not None]


# Why git commands break the branch flow (CLAUDE.md rule 14), or None. On main, the only commit is the one finishing
# a merge (after resolving conflicts); merges keep the branch in the history with --no-ff.
def main_branch_problem(command_line, branch, merging):
    if branch != "main":
        return None
    for name, words in git_subcommands(command_line):
        if name == "commit" and not merging:
            return "Committing straight onto main: make a feature branch, commit there, merge with --no-ff (rule 14)."
        stops_a_merge = any(word in ("--abort", "--continue", "--quit") for word in words)
        if name == "merge" and "--no-ff" not in words and not stops_a_merge:
            return "Merges into main use --no-ff, so the branch stays visible in the history (CLAUDE.md rule 14)."
    return None


# Runs git in the repo and returns its output, or "" when git fails.
def git(*arguments):
    # UTF-8 as the docs are, not the Windows code page.
    result = subprocess.run(["git", "-C", str(REPO_ROOT), *arguments], capture_output=True, encoding="utf-8",
                            errors="replace")
    return result.stdout.strip() if result.returncode == 0 else ""


# Blocks the call: Claude Code shows stderr to Claude when the exit code is 2.
def block(reason):
    print(reason, file=sys.stderr)
    sys.exit(2)


# Asks the user before a PreToolUse call runs, with the reason shown in the permission question.
def ask(reason):
    print(json.dumps({"hookSpecificOutput": {"hookEventName": "PreToolUse", "permissionDecision": "ask",
                                             "permissionDecisionReason": reason}}))


# Tells Claude something before a PreToolUse call runs, and shows it to the user too; never blocks.
def remind(text):
    print(json.dumps({"systemMessage": text,
                      "hookSpecificOutput": {"hookEventName": "PreToolUse", "additionalContext": text}}))


# The commands check (PreToolUse, Bash and PowerShell): blocks forbidden flags and breaks of the branch flow, asks
# before slow runs.
def check_commands(event):
    command_line = event.get("tool_input", {}).get("command", "")
    problem = forbidden_flags(command_line)
    if problem is None and any(name in ("commit", "merge") for name, _ in git_subcommands(command_line)):
        branch = git("rev-parse", "--abbrev-ref", "HEAD")
        merging = git("rev-parse", "-q", "--verify", "MERGE_HEAD") != ""
        problem = main_branch_problem(command_line, branch, merging)
    if problem is not None:
        block(problem)
    question = slow_run(command_line)
    if question is not None:
        ask(question)


# The build-files check (PreToolUse, Edit and Write): the text an edit would put in a build file.
def check_build_files(event):
    tool_input = event.get("tool_input", {})
    text = tool_input.get("new_string") or tool_input.get("content") or ""
    problem = forbidden_flags_in_build_file(tool_input.get("file_path", ""), text)
    if problem is not None:
        block(problem)


CHECKS = {"commands": check_commands, "build-files": check_build_files}


# The hook event Claude Code writes on stdin. utf-8-sig: a PowerShell pipe puts a byte-order mark first.
def read_event(stream):
    return json.loads(stream.read().decode("utf-8-sig") or "{}")


if __name__ == "__main__":
    CHECKS[sys.argv[1]](read_event(sys.stdin.buffer))
