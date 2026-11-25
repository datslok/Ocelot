# The personal check

Covers: `tools/personal_check.py`, `tools/test_personal_check.py`, `tools/githooks/`

Git hooks that refuse a commit holding personal details, so the repo can go public at any time. They run on every commit, the user's and Claude's alike, as git runs them, not Claude Code.

| Command | Does |
|---|---|
| `git config core.hooksPath tools/githooks` | Once per clone: git does not take hooks from a clone by itself |
| `python -I tools/personal_check.py staged` | The `pre-commit` hook: every line the staged diff adds |
| `python -I tools/personal_check.py message <file>` | The `commit-msg` hook: the message, without git's `#` lines |
| `python -I tools/test_personal_check.py` | Its tests, also run by the suite |

Each find prints as `personal: file:line: detail` and fails the commit. Lines a commit removes are not checked, nor binary files.

## What counts as personal

- **Home folders that name someone:** `C:\Users\<name>`, with either slash and in any case, and `/home/<name>`. Placeholders and variables (`%USERPROFILE%`, `$HOME`) name no one, so they pass.
- **Email addresses,** except the ones that are no one's: GitHub's noreply addresses (what commits use), the placeholder domains `example.com`, `.org` and `.net` (RFC 2606), and `git@` in a remote's address.
- **One's own list** in `~/.ocelot-private.txt`, outside the repo so it is never published: a word or phrase per line, matched ignoring case; `#` starts a comment. Without the file, only the patterns above run.

The author's name on a commit is not checked: commits carry it by design.

## Cost

A fraction of a second per commit, growing with the lines it adds; nothing when idle.

## Tests

`tools/test_personal_check.py` builds every sample address and home path from pieces at run time, so the test file holds none and passes its own check. It covers reading a diff (line numbers, hunks, an added line that looks like a file header), each pattern with its passes, the private list, and both hooks run in a git repo of their own.
