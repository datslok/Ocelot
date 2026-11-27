# The literal check

Covers: `tools/literal_check.py`, `tools/test_literal_check.py`

A Python script that fails when a C++ string or character literal in `src/` or `tests/` holds a character beyond ASCII. Such a character is written as an escape (`u"\u2028"`, `U'\u4E00'`; a narrow literal as its UTF-8 bytes, `"\xC3\xB7"`), for two reasons:

- **Nothing hides:** U+2028 and the soft hyphen look like a space or nothing at all, so a test reading `u"a b"` could test another character than it seems. Both were found in the tests when the check first ran.
- **Bytes the compiler cannot change:** a narrow literal's bytes follow the compiler's execution character set (GCC's `-fexec-charset`); an escape's never do (rule 8: no compiler-only behaviour).

Comments may hold any character. `benchmarks/` is not checked: its sample texts in Russian, Hindi and Chinese stay readable, and no test compares their bytes.

| Command | Does |
|---|---|
| `python -I tools/literal_check.py` | Prints each literal as `literal: path:line:column: U+2028 inside a literal: write it as an escape`; exit code 1 on any |
| `python -I tools/test_literal_check.py` | Its tests, also run by the suite |

## How it reads C++

A small scanner, not a compiler: it only needs to tell comments, literals and other code apart.

- **Comments:** `// a comment` to the line's end, past a backslash before the newline (translation phase 2 splices lines first); `/*` to `*/`.
- **Quoted literals:** from the quote to the next unescaped one; a literal cut short by its line's end stops there, since the compiler refuses it anyway.
- **Raw strings:** a quote right after `R`, `u8R`, `uR`, `UR` or `LR` ends only at `)delimiter"` ([lex.string]).
- **Digit separators:** a `'` inside a number (a word starting with a digit, or a dot and a digit, as [lex.ppnumber]) starts no character literal: `1'000`, `0x1'F.5'0`.
- **One problem a literal:** the first character beyond ASCII, with its line and column in characters.

Which files are C++ files of ours is the format check's (`formatted_files`, `docs/architecture/format-check.md`); this check keeps those in `src/` and `tests/` (`wants_check`). Its cost grows with those files, and only while the suite runs.

## Where it runs

- **The format hook,** after formatting a C++ file Claude wrote, names each such literal in that file to Claude (`docs/architecture/hooks.md`).
- **The suite** (`visible_tests.ps1`) checks every file, so hand edits are caught too.

## Tests

`tools/test_literal_check.py`: every kind of literal and prefix, escapes, comments (spliced lines, `*//`), digit separators, raw delimiters, an unclosed literal, and small repos for which folders are read. The hook's own test is in `tools/hooks/test_claude_hooks.py`.
