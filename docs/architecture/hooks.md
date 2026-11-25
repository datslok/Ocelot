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
| `commands` | PreToolUse, Bash and PowerShell | Blocks forbidden flags in a build and breaks of the branch flow; asks before slow runs |
| `build-files` | PreToolUse, Edit and Write | Blocks a forbidden flag written into a build file |

**Forbidden flags** (rule 3): `-DNDEBUG` removes the asserts, `-ffast-math` changes floating-point results, `-Ofast` turns `-ffast-math` on. A command is blocked only when it builds (its program is CMake, Ninja, Make or a compiler) or sets a `FLAGS` variable, so searching for or writing about the flags passes. Build files are `CMakeLists.txt`, `CMakePresets.json` and `.cmake` files; a flag in a CMake comment passes.

**The branch flow** (rule 14): on `main`, every commit is blocked except the one finishing a merge (`MERGE_HEAD` exists), docs-only ones too. A merge into `main` needs `--no-ff`; `--abort`, `--continue` and `--quit` pass.

**Slow runs:** building the `test262`, `wpt` or `reftest-save` target, with Ninja or `cmake --build`, asks the user.

## Reading a command line

A check sees each program a line runs, never text that only names one. Heredoc bodies are dropped. Quoted text is masked while the line is split at `;`, `|`, `&&`, `||` and line breaks, so a `;` in a commit message starts no command. Each command's program is its first word after PowerShell's `&` and bash's `VAR=value`, by bare name (`C:\x\Ninja.EXE` is `ninja`). Its words have quoted text emptied, for the program and target checks; its text keeps the quotes, where a flag may hide (`CMAKE_CXX_FLAGS="-O2 -DNDEBUG"`).

## Tests

`tools/hooks/test_claude_hooks.py` (`unittest`): each check's logic as functions fed made-up commands, and the script run end to end as Claude Code runs it. Planted bugs run with `-B` after deleting Python's `__pycache__` folder in `tools/hooks/`, as for the docs check.
