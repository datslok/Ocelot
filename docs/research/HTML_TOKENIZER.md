# The HTML tokenizer

How decoded text becomes tokens: what the HTML spec requires, the named character references, html5lib's tests, how Firefox, Blink, WebKit, Ladybird and Servo build theirs and make them fast, and the options for Ocelot. Read on Nov 28, 2026, against the Living Standard of Nov 27, 2026. Marked **[inf]**: a reading of the cited source, not something it states. Short link: P = [HTML parsing](https://html.spec.whatwg.org/multipage/parsing.html).

## What the spec requires

- **84 states** (P#tokenization, §13.2.5.1 to .84, counted from the headings): data, RCDATA, RAWTEXT, script data, PLAINTEXT (5); tag open, end tag open, tag name (3); the end-tag states of RCDATA, RAWTEXT and script data (3 each); script data escaped (8) and double-escaped (6); attributes and self-closing (9); comments (12); DOCTYPE (16); CDATA (3); processing instructions (5); character references (8).
- **Processing instructions are new:** `<?` now goes to the PI open state, not a bogus comment. A target is ASCII alpha or `_`, then alphanumerics, `-`, `_`; `xml` and `xml-stylesheet` (any case) become bogus comments; data ends at `?>` or `>`. Without them the spec had 79 states, Firefox's count.
- **Seven token types:** DOCTYPE (name, public id, system id, each "missing" until set, which is not the empty string; force-quirks), start and end tag (name, self-closing flag, attributes), comment, character, PI (target, data), end-of-file. The intro still lists six; the PI states create the seventh.
- **52 parse error codes** (P#parse-errors), their descriptions non-normative; most tree-builder errors have no code. An end tag with attributes or a trailing `/` is an error at its emission; an unacknowledged self-closing flag is the tree builder's.
- **Duplicate attributes** (§13.2.5.33): leaving the attribute name state, a name already on the token is `duplicate-attribute`; the new attribute is dropped but its value still consumed.
- **Appropriate end tag:** one whose name is the last start tag's emitted by this tokenizer; none before any start tag. RCDATA, RAWTEXT and script data end only at it; any other `</name` is flushed back as text.
- **The tree builder switches the state:** RCDATA for `title`, `textarea`; RAWTEXT for `style`, `xmp`, `iframe`, `noembed`, `noframes`, and `noscript` when scripting is on; script data for `script`; PLAINTEXT for `plaintext`. Fragment parsing starts in the state its context element gives.
- **CDATA asks the tree builder:** `<![CDATA[` opens a CDATA section only if the adjusted current node is outside the HTML namespace, else `cdata-in-html-content` and a bogus comment.
- **Preprocessing** (§13.2.3.5): CRLF, then lone CR, become LF (Infra's "normalize newlines"); surrogates, noncharacters and controls are errors, not changes. NUL is left to each state. **[inf]** A CR at a chunk's end waits for the next chunk.
- **Lookahead:** only the markup declaration open state ("the next few characters"), up to 7 (`DOCTYPE`, `[CDATA[`); named references read up to 32 more.
- **Reentrancy:** the tree builder may resume the tokenizer while it handles a token (`document.write`), the insertion point is relative to the next character, and a pause flag stops the tokenizer before each step. **[inf]** So the state lives in an object, never on the C++ stack, and the input can be spliced into.

## Character references

From [entities.json](https://html.spec.whatwg.org/entities.json), counted:

| | Count |
|---|---|
| Entries | 2231 (the spec: the list will not grow) |
| Without `;` (legacy, each also with `;`) | 106 |
| Two code points | 93 (none more) |
| Above U+FFFF | 133, the highest U+1D56B |
| Longest | `&CounterClockwiseContourIntegral;`: 32 characters after `&` |
| Distinct prefixes (trie nodes, with the empty one) | 9854 |
| Name text | 16641 bytes |

- **Named** (§13.2.5.78): the longest name that matches. In an attribute, a match without `;` followed by `=` or an alphanumeric stays literal, no error (`&notit;` is "¬it;" in text, literal in an attribute); elsewhere it is `missing-semicolon-after-character-reference`. No match: the ambiguous ampersand state, `;` after alphanumerics `unknown-named-character-reference`.
- **Numeric** (§13.2.5.84): 0, above 0x10FFFF or a surrogate give U+FFFD with their errors; a noncharacter is an error but kept; CR and controls are errors, and 27 values in 0x80 to 0x9F map as windows-1252 does (0x80 to U+20AC). **[inf]** The spec gives no overflow rule: values stop growing past 0x10FFFF.
- **Licence:** the spec's text CC BY 4.0, as the Encoding spec's data.

### How engines store them

| Engine | Design | Size |
|---|---|---|
| Blink, WebKit | Sorted table, one string pool with 16-bit offsets; the first letter picks a range, each later character narrows it by binary search (`equal_range`) | Blink 41167 B, WebKit 30040 B (21116 B with its 8-byte entries as intended) |
| Firefox | Sorted names; a table by second and first character gives a range (123 × 52), narrowed by walking both ends | 40167 B in 48 arrays |
| Ladybird | DAFSA (3872 nodes of 4 bytes) whose word counts number each name, a minimal perfect hash into the values | 24412 B, 21345 B packed |
| Servo | A perfect hash of every prefix, one hash per character | about 236 KB **[inf]** |

- **Speed is a wash:** on a typical file Firefox 113 ms, Ladybird's DAFSA 114, Blink 115, WebKit 116; worst case (`&supsetneqq;`) DAFSA 45.9 against Firefox's 50.6 ms. A flattened trie (39416 B) looks up in about 60 ns ([Liptak](https://www.ryanliptak.com/blog/better-named-character-reference-tokenization/)).
- **Ladybird's earlier code** tried each of the 2231 names with `starts_with`; the DAFSA made real pages 1.23 × faster and the binary 95 KiB smaller.
- **One character at a time, keeping the last full match** (all but Servo): longest-match and backtracking with no lookahead, so a reference split across chunks or `document.write` calls still matches. Ladybird's bug f3f80f241: input discarded while a reference was open gave a white page at an HTTP chunk boundary.

## The tests

**html5lib-tests' tokenizer suite** ([tokenizer/](https://github.com/html5lib/html5lib-tests/tree/master/tokenizer), MIT; our pinned commit c5495c5 of Nov 5, 2026), counted:

| File | Tests | | File | Tests |
|---|---|---|---|---|
| namedEntities | 4210 | | test4 | 85 |
| test3 | 1606 | | entities | 80 |
| numericEntities | 336 | | test1 | 69 |
| unicodeChars | 323 | | test2 | 46 |
| domjs | 40 | | contentModelFlags | 14 |
| unicodeCharsProblematic, escapeFlag | 5 each | | xmlViolation, pendingSpecChanges | 4, 1 |

- **6824 tests, 7050 runs** (a test runs once per initial state): Data 6708, Script data 89, RCDATA 74, RAWTEXT 71, CDATA section 56, PLAINTEXT 52. 32 set the last start tag; 10 are `doubleEscaped` (`\uHHHH` unescaped again, for lone surrogates).
- **JSON:** `input` (preprocessing is the runner's), `output` as `["StartTag", name, {attributes}, true?]`, `["Character", data]` with adjacent ones joined, no EOF. The README's `["ProcessingInstruction", data]` is out of date: the tests have target and data.
- **Errors:** 1800 tests list `{code, line, col}`, 1-based, in order; 49 codes appear. Servo compares only the count; Validator.nu's `TokenizerTester` (Firefox's source) runs the JSON.
- **xmlViolation** expects the spec's infoset coercion, not the tokenizer's output: left out **[inf]**.
- **Chunks:** Servo also feeds each input split in 3 ways, which tests that the tokenizer resumes anywhere.
- **Tree-construction tests left html5lib** on Jun 26, 2026 ("now solely maintained on web-platform-tests"): [WPT html/syntax/parsing/resources](https://github.com/web-platform-tests/wpt/tree/master/html/syntax/parsing/resources), 62 `.dat` files, 1973 tests (BSD 3-Clause), with WPT wrappers that feed them by URL, `document.write` and one character at a time. The roadmap's milestone names html5lib for them.

## How shipped engines do it

| | Firefox | Blink | WebKit | Ladybird | Servo |
|---|---|---|---|---|---|
| Written | Java (Validator.nu), translated to C++ | C++ | C++ (Blink's 2010 ancestor) | Rust since May 2026 (2960 lines of C++ removed) | Rust (html5ever) |
| State machine | One `stateLoop`, a labelled loop per state, `continue stateloop` | `switch` to re-enter, `goto` between states (macros) | As Blink | `loop { match state }` | `match state` in `step()`, `go!` macro |
| Input | UTF-16 buffers | 8- or 16-bit segments | 8- or 16-bit segments | UTF-16 or Latin-1, widened on need | UTF-8 tendrils |
| Token | None: calls the tree builder directly | One reused, 256 inline units for data, 32 per attribute name and value | One reused, data 256, value 64; frees past 16 KB | One reused, filled in place | One `Tag` per tag |
| Text | Slices of the input | Buffered in the token | Buffered, ORed to know if 8-bit | Slices of the input | Zero-copy slices |
| Names | Static tables of known names at tokenize time | Interned by the tree builder **[inf]** | Direct-mapped name cache (512 and 2048 slots) | Interned, plus a known-tag id | Atoms |

- **Off the main thread:** Firefox has tokenized and built trees on a parser thread since Firefox 4 (2010), replaying tree operations on the main thread. Blink's background tokenizer (2013) was replaced in 2020 by a budgeted parser on the main thread, for "a faster time-to-first paint"; WebKit removed its copy in 2014.
- **Who runs the JSON tests:** Validator.nu (so Firefox's tokenizer) and Servo; Blink, WebKit and Ladybird run the tree-construction tests and WPT. Ladybird reported 6981 passing, 226 skipped at the switch to Rust.

### What made them fast

| Change | Gain |
|---|---|
| Ladybird: a tag written plainly read in one go at `<`, falling back to the states | 4.4% fewer instructions (14 of 308 ms on the HTML spec) |
| Ladybird: a known-tag id at the name's end, set membership a bit test | About 6% |
| Ladybird: an attribute list only at a tag's first attribute | 2% fewer instructions |
| Ladybird: one token filled in place | About 1% |
| Ladybird: line and column computed on request from offsets | Not stated |
| Ladybird, SSE2/NEON scan of text and quoted values | 2% (HTML spec), 5% (ECMA-262) |
| html5ever, SSE2 scan of the data state | Plain text 75% faster; tag-heavy pages unchanged once short runs skip it |
| Firefox, SIMD data state (Firefox 146) | About 3% on one Speedometer 3 subtest; 36 KB of binary |
| Blink, Highway scan of script, RAWTEXT, quoted values | 2% on Speedometer 3 jQuery |

- **Scanning:** Lemire measured 2.0 GB/s scalar against 5.8 to 6.8 GB/s SIMD for finding `<`, `&`, `\r`, `\0` on an M2 ([blog](https://lemire.me/blog/2024/06/08/scan-html-faster-with-simd-instructions-chrome-edition/)). Blink and WebKit first used a 128-entry flag table, scalar.
- **Whole parsers:** lol-html's lexer 396 MiB/s against html5ever's 50 on Wikipedia ([benchmark](https://github.com/y21/rust-html-parser-benchmark)); Lexbor about 235 MB/s on a 2012 i7. Both store tokens as ranges into the input.

## Options for Ocelot

**The state machine.**

- **A `switch` in a loop, one `case` per spec state, its spec section in a comment:** readable, the state in a field, so it stops and resumes anywhere; hot states loop inside their `case`. Ladybird's and Servo's shape.
- **`goto` between labels (Blink, WebKit):** saves a jump per character, through macros. Rule 12's exception if a profile ever asks.

**How tokens leave.**

- **Pulled (Blink, Ladybird):** the tree builder asks for the next token, changes the state between calls, and passes whether CDATA is allowed. Nothing on the stack between tokens.
- **Pushed to a sink (Servo, Firefox):** the tokenizer calls the tree builder per token; the sink's return value switches the state. Needs the same reentrancy care for `document.write`.

**The token.** One reused token, attributes kept between tags (Blink, WebKit, Ladybird): no allocation per tag once warm, memory bounded by the largest tag seen (WebKit gives back past 16 KB). Text runs as ranges of the input are a later saving; html5lib's runner joins them anyway.

**Names.** Plain UTF-16 now; known-tag ids and atoms belong to the DOM (layer 4) and come with the tree builder, Ladybird's 6% the reason to add them then.

**Named references.**

| | Sorted table, first-letter range, per-character narrowing | DAFSA |
|---|---|---|
| Size | About 21 to 30 KB | About 21 to 24 KB |
| Speed | The same within 3% | The same; 9% better worst case |
| For | Plain to generate and read | Smallest |
| Against | A few KB more | A generator that builds and minimises an automaton |

Both match one character at a time, keeping the last full match.

**Parse errors.** A code and an input offset, reported through an optional callback; line and column counted on request from offsets (Ladybird). No cost when nobody listens [inf].

**The tests' JSON.** No JSON reader exists in C++. Either a Python script in `tools/` turns html5lib's `.test` files into a plain line format at build time (rule 5: logic in Python), or a small JSON reader in `tests/`.

**Speed work.** Scalar first, with a flag table for the hot loops. SIMD gave 2 to 3% in shipped engines; rule 8 lets only the JIT assume x86-64, so it would need a portable fallback: a later step, measured.

**Costs [inf].** CPU grows with the characters read, each once, plus the longest tag or reference; RAM is the entity table (static), one token's buffers and the input not yet consumed. Nothing runs when no input arrives.
