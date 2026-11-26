# Unicode

Covers: `src/unicode/`, `tools/code_point_trie.py`, `tools/generate_unicode.py`, `tools/test_code_point_trie.py`, `tools/test_generate_unicode.py`

Character data generated from the Unicode Character Database, which `tools/fetch_ucd.py` downloads (`build.md`). Why by hand, and how other engines store it: `docs/research/UNICODE.md`.

## The code point trie

`tools/code_point_trie.py` turns one byte for each of the 1114112 code points into a trie; `src/unicode/code_point_trie.h` reads it, inline, the same way. A lookup is two memory reads in the BMP and three above it.

| Code points | Read |
|---|---|
| Below U+0080 | `data[c]`: ASCII's two blocks come first and are never shared |
| Below U+10000 | `data[index[c >> 6] + (c & 63)]` |
| Below `highStart` | `chunks[(c - 0x10000) >> 12]` gives a chunk in `index`, whose 64 offsets each point to a block in `data` |
| From `highStart` on, and any number past U+10FFFF | `highValue` |

- **Shared blocks:** `data` stores each distinct block of 64 values once, and `index` each distinct chunk of 64 offsets once, so long runs of one value cost one block.
- **`highStart`** is the lowest multiple of 4096, at least U+10000, from which every code point has the value of U+10FFFF.
- **Limits:** values are bytes; offsets are 16 bits, so `data` and `index` stay under 65536 entries plus a block, or the build stops with `TrieError`.
- **Safe for any number:** the builder checks every offset stays in its array, so `get()` needs no checks for code points a page sends; nothing is read past `highStart`.
- **Above the BMP we differ from UCPTrie,** which uses four stages (6:5:5:4): one stage of 4096-code-point chunks over the same 64-value blocks is simpler, and coarser.

## Generating C++

`tools/generate_unicode.py <ranges file> <name> <output folder>` reads a file in the UCD's format (`0041..005A ; Value # comment`) and writes `<name>.h` and `<name>.cpp`; CMake runs it at build time into `build/<preset>/generated/`, included from there.

- **Defaults:** the `# @missing:` lines (UAX #44 §4.2.10) apply first, in file order, the first covering 0000..10FFFF; data lines override them.
- **Names:** `unicode_test_values` gives `enum class UnicodeTestValues`, numbered in the order values are first named (the first `@missing` value is 0), `unicodeTestValuesNames` with each value as the file spells it, and `unicodeTestValuesTrie`, all in namespace `unicode`.
- **Kept in step:** the generated `.cpp` asserts the C++ reader's block and chunk shifts are the ones the trie was built for.
- **Refused:** lines that are not `code points ; value`, code points not in upper-case hex or past U+10FFFF, backwards ranges, no `@missing` line over everything, more than 256 values (`GenerateError`, `TrieError`; the build stops).

## Tests

- **`tools/test_code_point_trie.py`** reads back every code point, and numbers past U+10FFFF, for one value, ranges across each boundary the lookup changes at, and random runs. It checks that blocks and chunks are shared, that ASCII is direct, and that values past a byte or data past 16-bit offsets are refused.
- **`tools/test_generate_unicode.py`** checks the reading of range files and what is refused.
- **`tests/code_point_trie_test.cpp`** checks the C++ reader on a trie generated from `tests/data/unicode_test_values.txt`: every code point against its own reading of the file, numbers past U+10FFFF, the value names, and that every offset stays inside its array. The file's ranges sit on each side of the lookup's boundaries, and one block repeats another so that data past ASCII is out of code point order.
