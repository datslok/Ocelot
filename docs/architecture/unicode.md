# Unicode

Covers: `src/unicode/`, `tools/code_point_trie.py`, `tools/generate_unicode.py`, `tools/generate_break_machine.py`, `tools/test_code_point_trie.py`, `tools/test_generate_unicode.py`, `tools/test_generate_break_machine.py`

Character data generated from the Unicode Character Database, which `tools/fetch_ucd.py` downloads (`build.md`). Why by hand, and how other engines store it: `docs/research/UNICODE.md`.

## The code point trie

`tools/code_point_trie.py` turns one byte for each of the 1114112 code points into a trie; `src/unicode/code_point_trie.h` reads it, inline, the same way. A lookup is two memory reads in the BMP and three above it.

| Code points | Read |
|---|---|
| Below U+0080 | `data[c]`: ASCII's two blocks come first and are never shared |
| Below U+10000 | `data[index[c >> 6] + (c & 63)]` |
| Below `highStart` | `chunks[(c - 0x10000) >> 12]` gives a chunk in `index`, whose 64 offsets each point to a block in `data` |
| From `highStart` on, and any number past U+10FFFF | `highValue` |

- **Shared blocks,** as ICU's builder ([umutablecptrie.cpp](https://github.com/unicode-org/icu/blob/main/icu4c/source/common/umutablecptrie.cpp)): a block already anywhere in `data`, at any offset, is read from there, and a new one starts inside the end of `data` where they match; `index` stores each distinct chunk of 64 offsets once. Long runs of one value cost one block. Against blocks shared only at block boundaries, this makes the four phase 1 tables 13% smaller (81346 to 70814 bytes), the lookup unchanged.
- **`highStart`** is the lowest multiple of 4096, at least U+10000, from which every code point has the value of U+10FFFF.
- **Limits:** values are bytes; offsets are 16 bits, so `data` and `index` stay under 65536 entries plus a block, or the build stops with `TrieError`.
- **Safe for any number:** the builder checks every offset stays in its array, so `get()` needs no checks for code points a page sends; nothing is read past `highStart`.
- **Above the BMP we differ from UCPTrie,** which uses four stages (6:5:5:4): one stage of 4096-code-point chunks over the same 64-value blocks is simpler, and coarser.

## Generating C++

`tools/generate_unicode.py <ranges file> <name> <output folder>` reads a file in the UCD's format (`0041..005A ; Value # comment`) and writes `<name>.h` and `<name>.cpp`; CMake runs it at build time into `build/<preset>/generated/`, included from there.

- **Defaults:** the `# @missing:` lines (UAX #44 §4.2.10) apply first, in file order, the first covering 0000..10FFFF; data lines override them. A file without them, as `DerivedGeneralCategory.txt`, must list every code point.
- **One binary property** of a file naming several (`--binary Extended_Pictographic` over `emoji-data.txt`, `--binary Default_Ignorable_Code_Point` over `DerivedCoreProperties.txt`): the lines naming it are `Yes`, every other code point `No`, as the file says of each property. Lines of three fields, an enumerated property in the same file (`DerivedCoreProperties.txt`'s Indic_Conjunct_Break, `@missing` line included), are left out.
- **A numeric property** (`--numeric PropertyValueAliases.txt ccc` over `DerivedCombiningClass.txt`): values are decimal numbers, stored as they are, but an `@missing` line's, a name there (`Not_Reordered`), read as its number in `PropertyValueAliases.txt` (`ccc; 0; NR; Not_Reordered`). Past 255, what the trie's byte holds, is refused.
- **Names,** in namespace `unicode`: `line_break` gives `enum class LineBreak`, its enumerators spelt as the file spells its values (`LineBreak::AL`, rule 4) and numbered in the order first named, `lineBreakNames`, `lineBreakTrie`, the lookup `lineBreak(codePoint)` and `nameOf(LineBreak)`, the value as text. A binary property gives `isExtendedPictographic(codePoint)`, a `bool`; a numeric one `canonicalCombiningClass(codePoint)`, a `std::uint8_t`.
- **Kept in step:** the generated `.cpp` asserts the C++ reader's block and chunk shifts are the ones the trie was built for.
- **Refused:** lines that are not `code points ; value`, code points not in upper-case hex or past U+10FFFF, backwards ranges, values that are not C++ names, a first `@missing` line not over everything, a file without one that leaves a code point out, a binary property the file never names, more than 256 values (`GenerateError`, `TrieError`; the build stops).

## The tables

`src/unicode/CMakeLists.txt` generates them at build time into the `unicode` library (headers in build/<preset>/generated/unicode, included as "unicode/line_break.h"), from the files `tools/fetch_ucd.py` unpacked into `build/third_party/UCD`. A file changed, or the generator, regenerates its table.

| Lookup | From | Values | Bytes |
|---|---|---|---|
| `lineBreak(c)` | `LineBreak.txt` | 49 (UAX #14's classes: `AL`, `ID`, `HH`...) | 26883 |
| `eastAsianWidth(c)` | `EastAsianWidth.txt` | 6 (`N`, `Na`, `A`, `W`, `F`, `H`) | 9137 |
| `generalCategory(c)` | `DerivedGeneralCategory.txt` | 30 (`Lu`, `Cn`...) | 29879 |
| `isExtendedPictographic(c)` | `emoji-data.txt` | yes or no | 4915 |
| `isDefaultIgnorableCodePoint(c)` | `DerivedCoreProperties.txt` | yes or no | 3580 |
| `canonicalCombiningClass(c)` | `DerivedCombiningClass.txt` | 56 numbers (0, 1, 6 to 36, 84...240) | 8344 |

- **General_Category from the derived file,** the user's pick: the same format as the others, every code point listed, made by Unicode from `UnicodeData.txt`, whose own layout (15 fields, ranges as First and Last lines) would need a reader of its own, wanted later for case mapping.
- **Canonical_Combining_Class** for shaping: which marks HarfBuzz reorders and when CGJ blocks a ligature (`text/modified_combining_class`, `shaping.md`), later normalization. Every class but 0 is a mark's (General_Category M) in Unicode 18, which a test checks.
- **Cost:** 82738 bytes of read-only data in the program, paged in only where text touches it; nothing at idle.

## Break machines

`tools/generate_break_machine.py <UCD folder> <machine folder> LineBreak line_break_machine <output folder>` turns Unicode's three draft files for a break state machine (PRI #555, the proposed UAX #14 §9.3, [L2/26-135](https://www.unicode.org/L2/L2026/26135-finite-automata.pdf)), which `tools/fetch_break_machines.py` downloads, into `unicode::lineBreakMachine` (`src/unicode/break_machine.h`). Why this machine: `docs/research/LINE_BREAKING.md`.

- **Symbols:** each symbol's UnicodeSet expression is evaluated over `LineBreak.txt`, `EastAsianWidth.txt`, `DerivedGeneralCategory.txt` and `emoji-data.txt`, property and value names matched loosely (UAX #44 LM3) through `PropertyAliases.txt` and `PropertyValueAliases.txt`, groups such as `gc=L` as their members. Sets are Python ints, one bit a code point. Only the notation the files use is read (nested `[ ]`, `\p{Property=Value}`, characters, `{strings}`, union by juxtaposition, `-` and `&` left to right); ranges, other escapes and union mixed with an operator at one level stop the build.
- **Checked:** every code point in exactly one symbol and every string in at most one (§9.3.1), a symbol holding `eot`, a `START` state, every lookahead both recorded and accepted, one transition at most from a state on a symbol, names that are safe C++ literals, at most 255 states and symbols.
- **Dictionary symbols** (SA, as Thai: `SAmMnmMc`, `SA_Mn|SA_Mc`): their characters go to their non-dictionary equivalents (AL's symbol, `CM`), the user's pick, as §9.3.4 allows without dictionary breaking. With the ten shadow symbols, which hold only strings for CSS's tailorings, twelve symbols are never met.
- **`BreakMachine`:** `symbol(c)` reads a trie of the symbols; `next(state, symbol)` reads one byte at `state * 72 + symbol`, `noTransition` where the file gives none; each `BreakState` has `accepting` (`No`, `Yes`, `Lookahead` with `acceptingLookahead`), the `lookahead` recorded on entering it, `mandatory`; `start` and `endOfText`. Names of symbols, states and lookaheads are kept for tests and debugging.
- **Size:** 72 symbols, 144 states, one lookahead (`ZW / CM`, at most `maxLookaheads`, 4, asserted by the generated source); a 21224-byte trie and 10368 bytes of transitions, generated in half a second.

## The line breaker

`unicode::LineBreaker(text)` over UTF-16 (`std::span<const char16_t>`, as the DOM's strings) gives each break in turn from `next()`: a `BreakOpportunity` of a position in code units and whether it is mandatory, nothing once the end is given. It runs the paper's `Get_Breaks` (§9.3.2), one turn of its outer loop a call, the paper's line numbers in the comments.

- **The run:** from the last break in `START`, read a symbol a code point and follow the transitions, remembering the last accepting place and its break type; when a lookahead was recorded and a state accepts it, the break goes there. With no transition, the break goes at the last accepting place, and the next call starts again from it.
- **Ends:** no break before the first code unit (LB2), the end always a mandatory break (LB3), no break at all in an empty text, as the paper's loop gives. The end's symbol is read once: a machine with a transition from the end on to more ends would otherwise loop.
- **Surrogates:** read by `base::codePointAt` (`base.md`): a pair is one code point, so no break falls inside it; a lone surrogate is read as itself, class SG, which LB1 resolves to AL.
- **Stalls:** the paper leaves the break unset when the machine fails before any state accepted; we break after one character, not mandatory, and count it in `stallCount()` (the user's pick). Unicode's machine never stalls on its test.
- **Cost:** grows with the text broken so far, as layout asks; the characters read past a break are read again by the next call. No allocation, a few words of state, nothing at idle. `LineBreaker(text, machine)` runs another machine, as the tests' stalling one.
## Speed

`ninja bench-line-breaks` runs `benchmarks/line_break_benchmark`: nanoseconds a UTF-16 code unit, the median of 5 rounds over 16384 code units of each sample (Article 1 of the Universal Declaration of Human Rights in eight scripts, and a line of emoji). It compares A, the machine's one symbol a character, with B, four property lookups (Line_Break, East_Asian_Width wide or not, the General_Category values the symbols name, Extended_Pictographic, and U+25CC) combined by a 2352-byte table. B lives only in the benchmark, built from A's trie and checked to give A's symbol at every code point. Its breaker time is A's, with B's lookup swapped in for A's.

| Text | A: symbol | B: four | Breaker (A) | Breaker with B |
|---|---|---|---|---|
| English | 0.78 | 1.23 | 2.62 | 3.07 |
| Russian | 0.82 | 2.13 | 3.19 | 4.49 |
| Thai | 0.79 | 2.14 | 2.45 | 3.79 |
| Chinese | 0.68 | 2.11 | 6.62 | 8.05 |
| Emoji | 0.61 | 1.61 | 2.63 | 3.63 |

- **One run's numbers** (release); another run differs by up to about 0.4 ns a cell, the ranking never.
- **A kept:** B makes the breaker 17% to 50% slower, and needs about 71 KB of tables against A's 21 KB, since nothing else uses the four yet.
- **Ideographic text costs more** because a break falls after nearly every character, and each break restarts the machine.
- **Debug** is about ten times slower: 22 to 63 ns a code unit.
- **Growth:** every reachable symbol (60) alone and in alternating pairs, at 16384 against 1024 code units. The largest ratios stay under 2.3 and change from run to run, timer noise on the short runs; a quadratic case would show 16. Longer patterns than pairs are not covered.
- **Against others:** ICU4X's state machine takes about 6 to 9 ns a byte of English (`docs/research/LINE_BREAKING.md`), on unknown hardware.

## Tests

- **`tools/test_code_point_trie.py`** reads back every code point, and numbers past U+10FFFF, for one value, ranges across each boundary the lookup changes at, and random runs. It checks that blocks and chunks are shared, that a block overlaps the end of the data and is found at any offset, that ASCII is direct, and that values past a byte or data past 16-bit offsets are refused.
- **`tools/test_generate_unicode.py`** checks the reading of range files (defaults, files listing every code point, one binary property of several), the C++ names written, and what is refused.
- **`tools/test_generate_break_machine.py`** checks the set evaluator over a small made-up UCD (names, loose matching, groups, each operator, left to right, strings), the symbols' partition, dictionary symbols moved, the states' fields, the transition table's layout, and what is refused.
- **`tests/line_break_machine_test.cpp`** checks every state and transition against a second reading of Unicode's files, the symbols of characters UAX #14 names (Thai's among them), that exactly the twelve shadow and dictionary symbols are never reached, and a few steps (`CR × LF`, then a mandatory break).
- **`tests/line_breaker_test.cpp`** runs all 19346 lines of `LineBreakTest.txt` as UTF-16 (each break exactly the file's `÷`, none inside a pair, no stall), then what the file does not show: mandatory breaks after LF, CR LF, NEL and U+2028 and at the end, not after a space; empty text; surrogate pairs and lone surrogates; a made-up machine that stalls, over ASCII and over a pair; nothing after the end.
- **`tests/code_point_trie_test.cpp`** checks the C++ reader on a trie generated from `tests/data/unicode_test_values.txt`: every code point against its own reading of the file, numbers past U+10FFFF, the value names, and that every offset stays inside its array. The file's ranges sit on each side of the lookup's boundaries, and one block repeats another so that data past ASCII is out of code point order.
- **`tests/unicode_properties_test.cpp`** checks each of the four tables at every code point against its UCD file, read again by `tests/unicode_checks.h` (which also checks every offset stays inside its array), that `DerivedGeneralCategory.txt` leaves no code point out, and characters whose values the specs name, Unicode 18.0's moves of SOFT HYPHEN and EN DASH among them.
