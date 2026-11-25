"""Checks Claude Code runs around Claude's tool calls, so CLAUDE.md's hard rules a script can check are checked.

Registered in .claude/settings.json; how each works: docs/architecture/hooks.md; tested by
tools/hooks/test_claude_hooks.py.
Usage: python -I tools/hooks/claude_hooks.py <check>, with the hook event as JSON on stdin.
Exit code 2 blocks the call and shows stderr to Claude; asking the user or reminding Claude is JSON on stdout.
"""

import json
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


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


# The commands check (PreToolUse, Bash and PowerShell). Its checks arrive in the next steps.
def check_commands(event):
    pass


CHECKS = {"commands": check_commands}


# The hook event Claude Code writes on stdin. utf-8-sig: a PowerShell pipe puts a byte-order mark first.
def read_event(stream):
    return json.loads(stream.read().decode("utf-8-sig") or "{}")


if __name__ == "__main__":
    CHECKS[sys.argv[1]](read_event(sys.stdin.buffer))
