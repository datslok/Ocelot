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
| `commands` | PreToolUse, Bash and PowerShell | Blocks forbidden flags in a build, breaks of the branch flow, and a commit on a feature branch changing code but not `ROADMAP.md`; asks before slow runs; reminds of the docs before a commit |
| `build-files` | PreToolUse, Edit and Write | Blocks a forbidden flag written into a build file |
| `format` | PostToolUse, Edit and Write | Formats the C++ file just written with `.clang-format` |
| `copies` | Stop | Keeps the turn going while one of Claude's browser copies runs |

**Forbidden flags** (rule 3): `-DNDEBUG` removes the asserts, `-ffast-math` changes floating-point results, `-Ofast` turns `-ffast-math` on. A command is blocked only when it builds (its program is CMake, Ninja, Make or a compiler) or sets a `FLAGS` variable, so searching for or writing about the flags passes. Build files are `CMakeLists.txt`, `CMakePresets.json` and `.cmake` files; a flag in a CMake comment passes.

**The branch flow** (rule 14): on `main`, every commit is blocked except the one finishing a merge (`MERGE_HEAD` exists), docs-only ones too. A merge into `main` needs `--no-ff`; `--abort`, `--continue` and `--quit` pass.

**The roadmap line** (rule 2): on a feature branch, a commit changing code (`src/`, `tests/`, `tools/`, the root build files) must change `ROADMAP.md` too, ticking or rewriting its step's line, or listing the piece it finishes. Docs-only commits and merge commits pass. It cannot see a split only announced in chat, which rule 2 covers: the pieces go on the roadmap before their code.

**Slow runs:** building the `test262`, `wpt` or `reftest-save` target, with Ninja or `cmake --build`, asks the user.

**Formatting** (CLAUDE.md, Conventions): a C++ file Claude wrote that is ours to format is formatted in place with the project's `.clang-format`. Which files are ours and where clang-format is found are the format check's (`docs/architecture/format-check.md`), imported: one home for each. The project is found from `CLAUDE_PROJECT_DIR`, not the shell's folder, which a `cd` moves. Not finding clang-format, or its failing, is shown to Claude, so no file stays unformatted in silence. Only the file written changes. Then each literal in that file holding a character beyond ASCII is named to Claude (`docs/architecture/literal-check.md`), so a hidden character is fixed while the file is open.

**Leftover copies** (rule 1): when Claude's turn ends, any `ocelot.exe` whose command line holds `--pipe claude` or `--pipe claude-<something>` blocks the end, with how to quit it. Claude's copies always listen on such a pipe (`drive-browser` skill), the user's never do (theirs is `main` unless they name another), so the user's are never named; a name merely starting with "claude", such as `claudette`, is not Claude's. `tasklist` looks first, as it is quick and almost always finds nothing; only then PowerShell reads the command lines, which is slower. It blocks every time, `stop_hook_active` or not: a copy Claude started, Claude can stop.

## Before a commit

Two reminders, never blocks: a number retuned on purpose vanishes too, and most commits (fixes, tuning) change nothing a doc describes. Changes are measured against `HEAD`, new files included, since `git add -A && git commit` stages in the same command.

- **Vanished facts** (`.claude/rules/docs.md`, "Compact, never lose meaning"): each fact a changed doc had at `HEAD` that no doc has now, by the doc it was in, at most 30. Facts are backticked names, link targets, and numbers that say something: a decimal, two digits or more, or a unit. A current doc's fact (`is_current_doc` in the docs check) is kept only by a current doc, so the build log naming it does not stand in for its description dropped from an architecture file. The roadmap's, build log's and research's facts may move anywhere.
- **Docs reminder:** changed code whose architecture file did not change, by that file. Code is anything in `src/`, `tests/` or `tools/`, the root build files, and whatever a `Covers:` line claims; never a doc. Its file is the one with the longest covering prefix (`covering_docs` in the docs check); code no line claims is named too, so it gets a home.

## Reading a command line

A check sees each program a line runs, never text that only names one. Heredoc bodies are dropped. Quoted text is masked while the line is split at `;`, `|`, `&&`, `||` and line breaks, so a `;` in a commit message starts no command. Each command's program is its first word after PowerShell's `&` and bash's `VAR=value`, by bare name (`C:\x\Ninja.EXE` is `ninja`). Its words have quoted text emptied, for the program and target checks; its text keeps the quotes, where a flag may hide (`CMAKE_CXX_FLAGS="-O2 -DNDEBUG"`).

## Tests

`tools/hooks/test_claude_hooks.py` (`unittest`): each check's logic as functions fed made-up commands, and the script run end to end as Claude Code runs it. Planted bugs run with `-B` after deleting Python's `__pycache__` folder in `tools/hooks/`, as for the docs check.
