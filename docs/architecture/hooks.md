# Claude Code hooks

Covers: `tools/hooks/`, `.claude/settings.json`

Scripts Claude Code runs around Claude's own tool calls, so the hard rules in `CLAUDE.md` that a script can check are checked instead of remembered. They run only while Claude works: nothing of them is in Ocelot, so they cost the browser no RAM or CPU.

| Command | Does |
|---|---|
| `python -I tools/hooks/claude_hooks.py <check>` | One check, the hook event as JSON on stdin; Claude Code runs it, as `.claude/settings.json` registers it |
| `python -I tools/hooks/test_claude_hooks.py` | The hooks' tests; `visible_tests.ps1` runs them too |

## How a check answers

- **Block:** exit code 2 with the reason on stderr. Claude Code cancels the call and shows the reason to Claude.
- **Ask:** a PreToolUse permission question (`permissionDecision` `ask`) shown to the user, who decides.
- **Remind:** text for Claude (`additionalContext`) and the user (`systemMessage`); the call goes ahead.
- **Pass:** exit code 0, nothing printed.

The event is read as UTF-8 with an optional byte-order mark, which a PowerShell pipe puts first. A check that crashed would let the call through, so the tests feed it one.

## The checks

| Check | Event | Does |
|---|---|---|
| `commands` | PreToolUse, Bash and PowerShell | Registered; its checks arrive with the next steps of `claude-hooks` |

## Tests

`tools/hooks/test_claude_hooks.py` (`unittest`): each check's logic as functions fed made-up commands, and the script run end to end as Claude Code runs it. Planted bugs run with `-B` after deleting Python's `__pycache__` folder in `tools/hooks/`, as for the docs check.
