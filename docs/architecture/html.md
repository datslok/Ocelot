# HTML

Covers: `src/html/`, `tools/fetch_html5lib_tests.py`, `tools/fetch_wpt_tree_tests.py`, `tools/convert_tokenizer_tests.py`, `tools/test_convert_tokenizer_tests.py`, `tools/fetch_entities.py`, `tools/generate_entities.py`, `tools/test_generate_entities.py`

The HTML spec's parsing (https://html.spec.whatwg.org/multipage/parsing.html), built in phase 2's order (`ROADMAP.md`). So far, the encoding sniffing algorithm, which encoding a page's bytes are in, and the tokenizer that reads the decoded text. The decoders themselves are `encoding/`'s (`encoding.md`); the research is `docs/research/ENCODING.md` and `docs/research/HTML_TOKENIZER.md`.

## Sniffing a page's encoding (`html/encoding_sniffing.h`)

`sniffEncoding(start, transportEncoding, fallback)` gives the encoding and its confidence: certain when nothing may change it, tentative when a `<meta>` the parser meets later may.

| Step | Source | Confidence |
|---|---|---|
| 1 | A byte order mark (`encoding::bomSniff`) | certain |
| 2 | The user's override: not yet, it needs a menu | |
| 3 | Waiting for bytes: the caller's, passing the first 1024 bytes or the whole stream when shorter | |
| 4 | `transportEncoding`, the encoding Content-Type's charset names | certain |
| 5 | The prescan of the first `prescanLength` (1024) bytes | tentative |
| 6 to 8 | A parent document's, an earlier visit's, a detector's: not yet (frames, history; no detector is planned) | |
| 9 | `fallback`, the setting below | tentative |

- **1024 bytes, never a timer:** the spec requires declarations within the first 1024 bytes and encourages browsers to stop there; a wait in milliseconds would read the clock (CLAUDE.md rule 10).
- **A `<meta>` past 1024 bytes** is the parser's, by the spec's "change the encoding", when the tree builder lands (`ROADMAP.md`).

## The prescan (`html/prescan.h`)

`prescan(bytes)` is the spec's byte loop, its end condition the end of the bytes given. `html/meta_charset.h`'s `extractEncodingFromMeta(content)` reads a `content` attribute's charset.

- **What it skips:** comments (`<!--` to the first `-->`, whose dashes may be the opening ones, so `<!-->` and `<!--->` end at once), every other tag's attributes, read and dropped (an end tag's too), and `<!`, `</`, `<?` up to `>`. Text in between is bytes: a `<meta>` inside a script's text counts, as in the spec.
- **A `<meta>`:** its first of each attribute name; `charset` names the encoding at once, `content` only beside `http-equiv="content-type"` and only if no charset came first. A name no encoding has passes that meta over. UTF-16 becomes UTF-8 and x-user-defined windows-1252: a page declaring either in ASCII bytes is not in it.
- **Attributes** as the spec's "get an attribute": names and values lowered A to Z only; quoted or unquoted values; an `=` before any name is part of the name.
- **Running out of bytes** anywhere is the spec's abort: then `getXmlEncoding(bytes)` reads a `<?xml ... encoding="...">` at the very start, a quoted label with no space or control inside. UTF-16 XML declarations (`<?x` in UTF-16) are checked before the loop.
- **Cost:** one pass over at most 1024 bytes, attribute names and values copied as they are read.

## The fallback setting (`html/html_settings.h`)

`html.fallbackEncoding`, step 9's encoding: windows-1252 by default, as the spec suggests for most locales and Firefox uses. A choice among the spec's names for windows-1252, UTF-8 and the encodings its locale table suggests (16 in all); any other is refused.

## The tokenizer (`html/tokenizer.h`)

The spec's state machine (§13.2.5), one `case` per state and one function per state, its section number and link above it, in the spec's order: all 84.

- **Pulled:** `appendInput(text)` and `closeInput()` feed it; `nextToken()` gives the next token, or nullptr when the input runs out first. The tree builder handles each token before asking again, so `switchTo(state)` lands between tokens. Every bit of state is a member, so it stops anywhere and resumes when more input arrives.
- **One token reused:** the token being built, its strings keeping their memory from tag to tag, and a second for a run of characters, handed out first when a tag ends it. After the end-of-file token, the end-of-file token again.
- **The appropriate end tag:** a start tag's name is kept when it is emitted; `setLastStartTagName` sets it for fragment parsing and the tests. RCDATA's, RAWTEXT's and script data's less-than sign, end tag open and end tag name states are one function each, given the state to fall back to; the spec writes them out per kind.
- **CDATA sections:** `<![CDATA[` opens one only when the tree builder has said, with `setCdataAllowed`, that the adjusted current node is outside the HTML namespace (SVG or MathML); otherwise it is a bogus comment with cdata-in-html-content, as html5lib's tests expect. A NULL inside is kept for the tree builder's foreign content rules.
- **Script data's escapes:** inside `<!--` a script is escaped text, and after `<!--<script` double-escaped text, where `</script>` does not end the script. The spec's escaped and double-escaped states come in pairs of the same shape, one function per pair given the kind: the text, dash and dash dash states, and the double escape start and end.
- **Lookahead** (`<!--`, `DOCTYPE`, `[CDATA[`, `PUBLIC`, `SYSTEM`): `InputStream::lookahead` answers match, mismatch, or needs more input when what has arrived so far matches the word's start; the tokenizer then waits, the current character kept to read again.
- **Parse errors** go to the reporter given with `setErrorReporter`, with the line and column (UTF-16 code units, so a character past U+FFFF is two columns); none, and positions are never counted. html5lib places an error at the character just consumed and the end of input one past the last, with three exceptions the code follows: incorrectly-opened-comment at the next character (the markup declaration open state consumes nothing), cdata-in-html-content at the last of `[CDATA[`, and an end of file inside a processing instruction's data where its token was created. Both missing-semicolon-after-character-reference errors and the numeric end state's sit at the spec's next input character, which is the current one when it waits to be reconsumed.

### Character references (`html/named_character_reference_matcher.h`)

- **The table:** `tools/fetch_entities.py` downloads `entities.json` from whatwg/html-build at a pinned commit (byte for byte the spec site's, `build.md`); `tools/generate_entities.py` writes a header and its source into `build/<preset>/generated/html/` at build time, included as `"html/named_character_references.h"`: 2231 entries of 8 bytes (the value as one or two UTF-16 units, every value fits; a 16-bit offset and an 8-bit length into one pool of names), sorted by bytes. A name starting the next one in that order shares its text (`amp` is the start of `amp;`): 17848 bytes of entries and a 16129-byte pool, 34 KB in all, more than the research's 21 to 30 KB (WebKit drops each name's first letter and packs harder).
- **The matcher** narrows the range of names starting with what has been read by a binary search per character (no first-letter index: one search costs the same), keeping the longest whole name met. So the spec's "maximum number of characters" needs no lookahead and works one character at a time, input in pieces included.
- **Going back:** once no name continues, what was read past the longest name was never consumed: `InputStream::rewindTo` makes the character after it the next (the name's start when none matched). While a name is being read, the text from its start is kept through `nextToken()`'s drop.
- **Numeric references** stop growing past U+10FFFF, so no number of digits overflows. The spec's table for 0x80 to 0x9F is read from windows-1252's index in `encoding/` rather than copied; the five numbers the table leaves out are themselves in that index.

### The input stream (`html/input_stream.h`)

- **Preprocessing:** CRLF and lone CR become LF as chunks arrive; a CR ending a chunk becomes LF at once and a LF starting the next is dropped, so nothing waits. A high surrogate ending a chunk waits for its partner; at the end of input it is read alone.
- **Input stream errors** (surrogates, noncharacters, controls but whitespace and NUL) are reported once per character, when a state first reads it: consumed, or looked at by the markup declaration open state, whose own error then follows. So they fall in the input's order among the tokenizer's.
- **Offsets are absolute** UTF-16 code units. Text already consumed is dropped at each `nextToken()` once 4096 units have gathered, keeping the line and column where it ends: memory grows with the text not yet consumed, and a position is counted from the last drop.

## The tree builder (`html/tree_builder.h`)

- **Pulls tokens and calls the DOM directly** (`docs/research/TREE_BUILDER.md`, the user's pick): `appendInput`, `closeInput` and `run()` as the tokenizer's, `run()` handling every token the input holds and returning true once the end-of-file token has stopped parsing. `parseDocument(text, document, scripting)` parses a whole text, for the tests and `--headless`. `html/` sits on layer 5, above `dom/` (`docs/LAYOUT.md`).
- **Files:** `tree_builder.cpp` the dispatcher and shared steps (implied end tags, closing a p, the generic text elements, stopping); `tree_builder_insertion.cpp` creating and inserting nodes; `tree_builder_head_modes.cpp` initial to after head; `tree_builder_body_modes.cpp` in body, text, after body, after after body; `open_elements.h` the stack and its four scopes; `active_formatting_elements.h` the list of active formatting elements; `element_categories.h` special, implied end tags, headings.
- **Built so far:** those ten modes. In body has every entry but what later substeps bring, which is "any other" tag until then: formatting elements and the adoption agency (3), table (4), frameset and template contents (5), math and svg (6), the fragment cases (7). A template is an element holding its children until then.
- **Quirks from the DOCTYPE** (`html/doctype_quirks.h`): `documentModeFor(doctype)` checks the spec's 63 quirks conditions (force-quirks, a name other than html, 3 exact public identifiers, 1 exact system identifier, 55 public prefixes, 2 HTML 4.01 prefixes without a system identifier), then its 4 limited-quirks ones, ASCII case-insensitively; no DOCTYPE is quirks. The tables are the spec's text, copied by script. Iframe srcdoc documents and the fragment parser's fixed mode come with iframes and fragments. Nothing reads the mode yet: tables (substep 4) and CSS will.
- **The list of active formatting elements** (`html/active_formatting_elements.h`): entries oldest first, a marker an entry without an element; each element keeps a copy of its token's attributes, for Noah's Ark (at most 3 of a name and attributes, in any order, after the last marker) and for reconstructing to copy. Pushing walks back to the last marker, as Blink's does. The tree builder uses it from substep 3b on.
- **Runs of characters:** the tokenizer joins characters into one token, so each mode takes a run at once: modes that treat whitespace apart split off its leading whitespace and reprocess the rest in the new mode; in body drops NULs and inserts the rest once.
- **Pending text** (the spec's, Nov 2026): characters gather at one insertion location and become a Text node, or continue the Text before it, when a token other than characters comes or an element is inserted.
- **Tag names** are looked up once per tag token in the document's names table, so the rules switch on ids.
- **Left out until they mean something:** the sanitizer, custom elements, speculative parsing and the redirection map (no JS, no fragments yet); a script's already started and preparing it (scripts never run); a meta's encoding change (`ROADMAP.md`'s late meta step); form association and resetting (forms); parse errors (no codes: comments mark where the spec has them).

## Tests

- **`tests/html5lib_tokenizer_test.cpp`:** html5lib-tests' tokenizer tests, turned into plain lines at build time by `tools/convert_tokenizer_tests.py` (`build/third_party/html5lib_tokenizer/tests.txt`: quoted strings with `\uXXXX` escapes, attributes sorted, characters joined), compared line for line with what the tokenizer gives, errors with their positions, each input fed whole and in pieces of 1, 2 and 3 code units. 6820 tests, 7046 runs (xmlViolation is left out: it expects the infoset coercion). All 7046 pass; an initial state the converter names but the test does not know is an error.
- **`tests/tokenizer_test.cpp`:** the same tokens whatever the chunk sizes (references and the attribute exception among them), waiting mid-tag, text before a tag, duplicate attributes, disallowed processing instruction targets, the end of file repeated, a token reset between tags, a name read across a drop, positions past dropped text, no reporter, RCDATA ending at the start tag it emitted, a `</script>` inside `<!--<script>` kept as text, `<!-->` closing at once, `<SCRIPT>` double-escaping as `<script>`, a CDATA section opened once the tree builder allows it. **`tests/named_character_reference_matcher_test.cpp`:** the table sorted, every name found as itself, the longest name kept, refusals, values of one and two units. **`tests/input_stream_test.cpp`:** newlines across chunks, surrogate pairs split, lookahead, columns in code units, dropping. **`tools/test_convert_tokenizer_tests.py`**, **`tools/test_generate_entities.py`:** the converter's and the generator's own.
- **`tests/html5lib_encoding_test.cpp`:** html5lib-tests' encoding tests, fetched at a pinned commit by `tools/fetch_html5lib_tests.py` (`build.md`): 59, 22 and 1 records, each sniffed with windows-1252 as the fallback. 75 pass; 7 put their `<meta>` past 1024 bytes and are listed as waiting, each with the step that will pass it (6 for the tree builder's late meta, one, with a non-ASCII byte before its meta, for phase 4's re-parse), checked to still get windows-1252 so the list must shrink when they pass. The scripted test needs JS; the chardet folder has no answers.
- **`tests/wpt_tree_test.cpp`:** WPT's 62 tree construction files (1973 tests, `tools/fetch_wpt_tree_tests.py`, `build.md`), each test parsed as a document and printed by `dom::printTree`, once with scripting off and once on unless it names one (`#script-on`, `#script-off`). The runs that pass are listed in `tests/data/wpt_tree_passing.txt`, as `<file> <number> script-on|off`: a listed run failing is a regression, a passing run not listed must be added, so the list only grows; on any difference this run's list is saved as `build/<preset>/wpt_tree_passing.txt` to look at and copy. Errors are not checked yet (no codes; the tree builder reports none), fragment tests wait for fragment parsing. After the first ten modes, 2182 of 3898 runs pass; of the tests using nothing later substeps bring, only 6 fail (webkit02's `selectedcontent`, which takes a copy of the selected option: the option's own DOM steps, not tree construction). **`tests/tree_tests.h`** reads the format: a test starts at `#data`, or at WPT's `#description` before it, opening the file or after a blank line; the expected tree is the last section, so its text lines are text whatever they look like. **`tests/tree_tests_test.cpp`:** the reader and the list's comparison on hand-written files. **`tests/tree_builder_test.cpp`:** a small document per rule of the modes built. **`tests/doctype_quirks_test.cpp`:** each kind of quirks condition, and the mode the tree builder sets. **`tests/active_formatting_elements_test.cpp`:** the list on its own: three of a family, what makes a family, markers bounding it, clearing to the last marker, removing and replacing.
- **`tests/prescan_test.cpp`:** meta forms, the pragma rule, first attributes winning, unknown labels, UTF-16 and x-user-defined, skipped constructs, running out mid-tag, UTF-16 and plain XML declarations.
- **`tests/meta_charset_test.cpp`:** quotes, ends, a `charset` without `=`, no escapes.
- **`tests/encoding_sniffing_test.cpp`:** the steps' order and confidences, the 1024-byte edge, the fallback's names and setting it by name.
