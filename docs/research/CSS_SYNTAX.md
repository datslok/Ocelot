# CSS syntax: the tokenizer and parser

How style sheet text becomes tokens, rules and declarations: what CSS Syntax 3 requires today (nesting included), the shared tests, HTML's own style sheet, how Blink, WebKit, Firefox and Ladybird build their parsers and what made them fast; the plan. Read on Dec 1, 2026, against the Editor's Draft of Nov 29, 2026 (ED) and the CR Draft of Oct 1, 2026 (TR). Marked **[inf]**: a reading of the cited source, not something it states. Short links: S = [css-syntax-3 ED](https://drafts.csswg.org/css-syntax-3/), N = [css-nesting-1](https://drafts.csswg.org/css-nesting-1/).

## What the spec requires

### Input

- **Preprocessing** (S#input-preprocessing): CR, FF and CR LF become LF; NUL and surrogates become U+FFFD (surrogates only reach CSS through the OM).
- **Bytes to text** (S#input-byte-stream, "determine the fallback encoding"): a BOM wins (Encoding's decode); then the HTTP charset; then the exact bytes `@charset "XX*";` at the start (one space, double quotes, XX in 0x01 to 0x21 or 0x23 to 0x7F), utf-16be and utf-16le read as utf-8; then the referring document's encoding; else UTF-8.
- **No `@charset` rule** (S#charset-rule): the parser sees an unknown at-rule and drops it.

### Tokens

- **25 types** plus EOF (S#tokenization): ident, function, at-keyword, hash, string, bad-string, url, bad-url, delim, number, percentage, dimension, unicode-range, whitespace, CDO, CDC, colon, semicolon, comma, and the six brackets.
- **Values:** ident, function, at-keyword, hash, string, url a string; hash a type ("id" when it would start an ident, else "unrestricted"); delim one code point; number, percentage, dimension a value and a sign character; number and dimension a type, integer or number; dimension a unit.
- **unicode-range only on request:** `consume a token` makes one only with "unicode ranges allowed", which S#consume-unicode-range-value sets when it tokenizes a `unicode-range` declaration's original text again. The old `<urange>` production is gone (issue 8835).
- **Non-ASCII ident code points** are a fixed list (S#tokenizer-definitions: B7, C0 to D6, D8 to F6, F8 to 37D, 37F to 1FFF, 200C, 200D, 203F, 2040, 2070 to 218F, 2C00 to 2FEF, 3001 to D7FF, F900 to FDCF, FDF0 to FFFD, 10000 and up), as custom element names (issue 7129).
- **Algorithms:** 11 "consume" steps (token, comments, numeric, ident-like, string, url, escaped code point, ident sequence, number, unicode-range, bad url's remnants) and 4 checks (valid escape, would start an ident, a number, a unicode-range).
- **Lookahead:** the current code point and at most 3 more **[inf]**: `<!--`, an exponent `e+1`, and the three-code-point checks.
- **Comments** are skipped at the start of each token, never tokens; EOF inside one is a parse error.
- **Escapes:** 1 to 6 hex digits and one whitespace after; 0, a surrogate or above U+10FFFF give U+FFFD; `\` at EOF is an error and U+FFFD; `\` before a newline is not an escape (a line continuation inside strings).
- **Strings and urls:** EOF ends a string (an error, the token kept); a raw newline makes a bad-string. `url(` then a quote is a function token; unquoted, inner whitespace not before `)`, a quote, `(` or a non-printable makes bad-url, whose remnants run to `)` past escapes.
- **Numbers:** the spec builds the value from its digits and exponent (S#consume-number) and sets no precision **[inf]**: CSS Values decides.
- **Errors never stop anything:** each recovers in place (§3 lets a UA abort; no browser does).

### The parser

- **Results** (S#css-tree): at-rules (name, prelude, and for block at-rules declarations and child rules), qualified rules (prelude, declarations, child rules), declarations (name, value, `!important`, and for custom properties and `unicode-range` the original text). A component value is a token, a function or a simple block.
- **The token stream** (S#parser-definitions): tokens, an index that only moves forward, and a stack of marks; `mark`, `restore a mark`, `discard a mark`. It must give back a declaration's original text.
- **10 entry points** (S#parser-entry-points): parse a stylesheet (from bytes), a stylesheet's contents, **a list of declarations** (the `style` attribute; the ED brought it back on Oct 1 and dropped "parse a block's contents"), a rule, a declaration, a component value, a list of them, a comma-separated list, and "parse" and "parse a list" by a grammar.
- **A stylesheet:** whitespace, CDO and CDC dropped; an at-keyword starts an at-rule; anything else a qualified rule.
- **A block's contents** (S#consume-block-contents), the nesting rule: try a declaration first (mark); if none comes back, restore and read a qualified rule that stops at `;`. Declarations after a nested rule start a new run, which becomes a **nested declarations rule** (issue 10386), so source order holds (issue 8738).
- **Cheap early exits** (the note in S#consume-block-contents): not an ident, no colon after it, a custom property (never retried as a rule), a `{` mid-value, or tokens after a `{}` value: then the second try is skipped or short **[inf]**: near linear.
- **`--foo:` lookalikes:** a qualified rule whose prelude starts with an ident beginning `--` and a colon is dropped with its block (top level) or up to the `;` (nested).
- **A declaration** (S#consume-declaration): ident, colon, the value up to `;`; a trailing `! important` (any case, whitespace allowed) sets the flag; whitespace trimmed both ends; a `{}` block must be the whole value (issue 9317).
- **Grammar check afterwards** (S#block-contents): every block parses the same; each rule's grammar then keeps what it allows (`<declaration-list>` for `@font-face`, `<rule-list>` for top-level `@media`, `<block-contents>` for style rules). An invalid declaration is dropped alone; an invalid rule, or an unknown at-rule, is dropped whole.
- **`@import` order is Cascade's**, not the parser's: after `@charset`, `@layer` statements and `@supports-condition` only, else invalid ([css-cascade-5](https://drafts.csswg.org/css-cascade-5/#at-import)).
- **Nesting** (N#syntax): a nested rule's prelude is a relative selector list; nested group rules are `@media`, `@supports`, `@container`, `@layer`, `@scope`. `&div` is invalid again (issue 8662).
- **Serialization** (S#serialization) asks only that parse, serialize, parse round-trips; an 11 by 12 table names the token pairs that need `/**/` between them.

## The tests

**css-parsing-tests** ([CourtBouillon/css-parsing-tests](https://github.com/CourtBouillon/css-parsing-tests), moved from SimonSapin's; CC0; last push Sep 24, 2025), counted:

| File | Tests | Entry point |
|---|---|---|
| component_value_list | 50 | A list of component values: the tokenizer suite in effect |
| one_component_value | 10 | A component value |
| declaration_list | 10 | A list of declarations |
| blocks_contents | 13 | A block's contents, nesting included |
| one_declaration | 21 | A declaration |
| one_rule | 14 | A rule |
| rule_list | 15 | A list of rules (gone from the spec) |
| stylesheet | 16 | A stylesheet |
| stylesheet_bytes | 28 | Bytes, with the HTTP and environment encodings |
| An+B | 128 | `<an+b>` |
| color_* (14 files) | 8061 | Colour parsing and serialization |

- **177 syntax tests** without colours and An+B. JSON pairs of input and output: `["ident","red"]`, `["number","1",1,"integer"]` (text, value, type), `["dimension","0",0,"integer","red"]`, `["hash","x","id"]`, blocks `["{}", ...]`, functions `["function","name", ...]`, rules `["qualified rule",prelude,block]`, `["declaration",name,value,important]`, errors `["error","bad-url"]` (9 kinds).
- **Its README follows the 2021 CR**: blocks_contents already has nesting (`z:x;a b{c:d}e:f` gives a declaration, a rule, a declaration), but nested declarations rules, `{}` in values and file names after removed entry points are older **[inf]**: expect a few expectations to differ from the ED, each checked against the spec.
- **rust-cssparser keeps its own copy** (still `urange.json`, no blocks_contents); tinycss2 and Crass run CourtBouillon's.
- **WPT [css/css-syntax](https://github.com/web-platform-tests/wpt/tree/master/css/css-syntax):** 52 tests: 27 JS and 1 reftest at the top, 21 charset tests (JS), 3 crash tests (no JS: an escape in an at-rule name, an unclosed `attr(`, unclosed brackets). The JS ones wait for CSSOM; the reftest and crash tests can run now.
- **Blink** writes its own: `css_tokenizer_test.cc` 16 tests, 248 cases; `css_parser_token_stream_test.cc` 37; a libFuzzer target.

## HTML's style sheet

From [§15 Rendering](https://html.spec.whatwg.org/multipage/rendering.html) (CC BY 4.0), counted:

| | Count |
|---|---|
| CSS blocks | 38, 22266 bytes |
| Style rules | 207, about 331 declarations, 89 properties |
| At-rules | `@namespace "http://www.w3.org/1999/xhtml"` atop 37 blocks; one `@media (scripting)` |
| `!important` | 11 |
| Rules using only the properties we compute | 81 (18 mix them with others, 108 use none) |

- **Not all one sheet:** 6 blocks are presentational hints (author level), 5 apply in quirks mode only, 1 to HTML documents only, 1 to ISO-8859-8 documents, 7 choose among `select` renderings. Body's 8px margin and `<font size>` are prose, not CSS.
- **The 81 rules need more than type selectors:** `:is` (16 uses in the sheet), `:not` (13), `:heading` and `:heading(n)` (10; headings are no longer `h1` to `h6`), `[x=v i]`, `[x=v s]`, `:first-of-type`, `:popover-open`, `:host()`, `>` and descendant combinators.
- **Their values are few:** font-family only `monospace`; font-size only `Nem`, `larger`, `smaller`; font-weight `bold`, `bolder`, `normal`; logical shorthands (`margin-block`, `margin-inline`, `padding-inline-start`); `tab-size` nowhere (view source's rule is ours).
- **Pasted together as is,** 36 of the 37 `@namespace` rules come after style rules and are dropped; Ladybird writes one prefixed `@namespace` at the top instead.

| Engine | Sheet | Built and loaded |
|---|---|---|
| Blink | `html.css` 91140 B (+ quirks 2588), LGPL | Compressed resource; html.css and quirks.css parsed at renderer start, once, leaked; SVG, MathML, view-source sheets on first use |
| WebKit | `html.css` 55322 B, LGPL; already `:heading` | Compiled to C arrays by a build script **[inf]** |
| Firefox | `html.css`, `ua.css`, `forms.css`, `quirk.css`: 73 KB, MPL | Parsed once in the parent into a 450 KB shared-memory block every content process maps (bug 1474793: about 300 to 400 KB saved a process) |
| Ladybird | `Default.css` 97559 B (+ quirks 1200), BSD | CMake's `embed_as_string()` makes a generated `.cpp`; copies the spec's sections with 20 links to them, plus ad-hoc rules (`body { margin: 8px }`) |

## How shipped engines do it

| | Blink | WebKit | Firefox (cssparser, Stylo) | Ladybird (Nov 2026) |
|---|---|---|---|---|
| Written | C++ | C++ (Blink's 2016 ancestor) | Rust | Rust, rewritten Nov 2026 |
| Token | 24 B: bit fields, length, a pointer or 8 inline bytes, a `double` | About 24 B **[inf]** | 32 B | 16 B: start, end, part, kind, flags; no value |
| Strings | Views of the input; escaped ones in a pool a sheet | Views of the input | Borrowed, or a counted string when escaped | Offsets into the source, read on demand |
| Whole sheet tokenized first | No: streaming since Sep 2024, one token ahead | **Yes**: a vector reserved at length / 3 ("3.5 to 5 characters a token") | No: on demand, one cached token | No: on demand, one token ahead |
| Declaration values | Lazy: a rule keeps its `{` offset; parsed on first match | Token ranges | Parsed at once into 32 B declarations | Source ranges; component values only when parsed |
| Off the main thread | No (tried, removed) | No | Yes | Yes, with a process-wide cache of parsed sheets |

- **Blink went streaming:** `CSSParserTokenStream` lived beside the older pre-tokenized `CSSParserTokenRange` from 2017 ("two parallel and partially interacting parsers") until the range parser was removed on Sep 6, 2024 (7910c0201d): one parser, no token vectors, no tokenizing twice **[inf]**. `Save()` and `Restore()` are an offset; a restore tokenizes again and "should generally be avoided".
- **Firefox's cssparser** has no token list: nested blocks are closures (`parse_nested_block`), `try_parse` saves a 16 B state, and one cached token makes the common one-token rewind free. Stylo parses every declaration at once. Parsing moved off the main thread (bugs 1346988, 1455115): tp6 load time down 13 to 15% on Facebook, 10% on Amazon, 4 to 5% on YouTube.
- **Ladybird's tokens hold no values** (987131f9be): whitespace and comments are flags on the next token, names and numbers are checked and left in the source, ASCII stays 8-bit. Its parser keeps declaration values as source ranges (6ce7996643).
- **WebKit's flat range** made a comma inside `( )` look top-level in one case (WPT PR 64561, Nov 2026): a correctness cost of pre-tokenized ranges.

### What made them fast

| Change | Gain |
|---|---|
| Blink: lazy declaration blocks (crbug 642722, 2016) | Sheet parsing 10 to 15% faster (3 ms at p50, 19 at p95); 2 to 3% slower if all parsed at once |
| Blink: SIMD scan for a block's `}` without tokenizing, bailing out on escapes, comments, nesting (58ce6c361c) | +24.3% parse geomean (Video 11164 to 8368 µs) |
| Blink: the stream straight to the value parser, no second tokenizing (c4660886da) | +11% |
| Blink: small-integer fast path in numbers (2b45df5752) | +3.8% |
| Blink: `Restore()` to the same place a no-op (d452b6d73b) | 3 to 4% once streaming: rewinds are frequent |
| Blink: `switch` dispatch over a table of function pointers | +1.8% (Zen 3), +2.5% (M1) |
| Blink: SIMD names (ac3b83f83f) | +2.3% (Zen), +3.3% (M1) |
| Blink: tokenizing `<style>` on a background thread, then removed (cc607d6a94) | First paint 0.4% slower on Windows; removing it +3.5% parse |
| Ladybird: value-free 16 B tokens, SIMD scans | 690 MB/s against 150 MB/s, on 47.5 MB of sheets from 69 sites |
| Ladybird: values as source ranges, selectors without component values | Corpus parse 2757 to 1636 ms; allocations 28.5 to 18.0 M; peak heap a sheet 93 to 47 MB |
| Firefox: UA sheets in shared memory | About 300 to 400 KB a content process |

- **Memory budgets as tests** (Ladybird's `memory_tests.rs`, CI ceilings): a style rule `.c` at most 104 B, a simple selector 16 B, a keyword declaration 10 B, a length 26 B, a 4-longhand shorthand 40 B.
- **Real sheets** (Web Almanac): median 75 to 80 KB of CSS a page compressed (p90 about 265 KB), 7 sheets, 613 rules (2022); bootstrap.css's 180 KB is about 51700 tokens in Lexbor (3.5 bytes a token). No published share of load time spent parsing CSS; Blink's perftest pages take 0.6 to 60 ms each parsed at once.

## Options for Ocelot

**Tokens: when.**

- **On demand, one token ahead (recommended; Blink, Firefox, Ladybird):** between tokens the tokenizer's whole state is a position, so the spec's mark is an offset and a restore re-reads from it; one cached token makes the common one-token rewind free (Firefox, Blink's 3 to 4%). Memory a parse: one token. Cost grows with the text read.
- **The whole sheet first (WebKit; the spec's literal list):** simplest rewinds, but about 16 to 24 B every 3.5 characters, 5 to 7 times the text, held while parsing **[inf]**; Blink left it.

**Tokens: what.**

- **Small, no values (recommended; Ladybird):** type, flags (integer, signed, id, escaped, unicode-range), and the source range; a name or string is copied out only if escaped, a number converted when asked. 16 B.
- **Values inside (Blink):** a `double` and an inline or pooled string; faster to read twice, 24 B.

**Declaration values.** Kept as a token range of the source; each property's parser reads its own range (Ladybird; Blink's +11% for not tokenizing twice). Blink's lazy blocks (+10 to 15%) and SIMD skip (+24%) come later, when a profile asks: the range kept now is what they need.

**Input.** UTF-16, as our DOM's text (a `<style>`'s text is a `std::u16string`) and a decoded sheet; preprocessed into one buffer first (Ladybird), so the tokenizer never sees CR, FF, NUL or a lone surrogate. Ladybird's 8-bit ASCII copy is a later saving.

**Nesting from the start.** The spec's block contents (declaration first, rule second, nested declarations rules) cost no more than a declaration list and need no second parser later.

**Tests.** css-parsing-tests pinned and converted by a Python script to plain lines, as html5lib's tokenizer tests (`tools/convert_tokenizer_tests.py`); a test-only printer builds the component values the JSON shows. Each expectation the ED changed is listed with its spec link. WPT's 3 crash tests and the reftest run when sheets reach pages.

**The default sheet: where the table goes.**

- **With the Selectors step (recommended):** this step embeds HTML's sheet as text (a Python script writes a `.cpp`, rule 5; one `@namespace` atop, as Ladybird), parses it once a process (Blink) and checks it parses with no rule lost. The table goes once `:is`, `:not`, `:heading(n)` and attribute selectors match, so the cascade is the real one.
- **Now, with type selectors only:** headings (`:heading(n)`), lists and the `[hidden]` rules would vanish, or need a hand-edited sheet: the table under another name.

**Values for our 17 properties.** A property parser from a declaration's tokens to today's `css::Declaration` (keywords, `em` and `px` lengths, `larger`, `bolder`) plus the logical shorthands the sheet writes. Here or with the cascade; here it gives the parser a user and lets tests check that the sheet's declarations read as the table's **[inf]**.

## The plan, in substeps

- **a. Tokenizer** (§4): preprocessing, 16 B tokens over UTF-16, one cached token, mark and restore; css-parsing-tests' token files.
- **b. Parser** (§5): the token stream, the entry points we use (stylesheet, stylesheet's contents, list of declarations, rule, declaration, component values), block contents with nesting, declarations as ranges; the rest of css-parsing-tests.
- **c. Property values:** our 17 longhands and `margin`, `padding`, `margin-block`, `margin-inline`, `padding-inline-start`, `padding-inline`; unknown or invalid declarations dropped.
- **d. HTML's sheet as text:** generated from a checked-in `html.css` (the spec's blocks, one `@namespace`, section links), parsed once a process; a test that it parses and its values read.

**Cost.** CPU grows with the sheet's text, once; idle and in the background nothing. RAM a parse: one token and the rule tree; a sheet keeps its text (about 22 KB for HTML's) and per rule its prelude range and declarations. The table (about 200 lines) goes with the Selectors step.
