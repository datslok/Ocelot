# HTML

Covers: `src/html/`, `tools/fetch_html5lib_tests.py`, `tools/convert_tokenizer_tests.py`, `tools/test_convert_tokenizer_tests.py`, `tools/fetch_entities.py`, `tools/generate_entities.py`, `tools/test_generate_entities.py`

The HTML spec's parsing (https://html.spec.whatwg.org/multipage/parsing.html), built in phase 2's order (`ROADMAP.md`). Here, the encoding sniffing algorithm, which encoding a page's bytes are in, and the tokenizer that reads the decoded text; the tree builder that turns its tokens into a DOM is `tree-builder.md`. The decoders themselves are `encoding/`'s (`encoding.md`); the research is `docs/research/ENCODING.md` and `docs/research/HTML_TOKENIZER.md`.

## Sniffing a page's encoding (`html/encoding_sniffing.h`)

`sniffEncoding(bytes, options)` gives the encoding and its confidence: certain when nothing may change it, tentative when a `<meta>` the parser meets later may. `SniffOptions` holds `transportEncoding`, `fallback`, the parser's `scripting` flag (for the head scan's noscript) and `wholeLocalFile`.

| Step | Source | Confidence |
|---|---|---|
| 1 | A byte order mark (`encoding::bomSniff`) | certain |
| 2 | The user's override: not yet, it needs a menu | |
| 3 | Waiting for bytes: the caller's, passing the whole stream | |
| 4 | `transportEncoding`, the encoding Content-Type's charset names | certain |
| 5 | In the prescan's place, the head scan below; around it the prescan's UTF-16 XML check first and `getXmlEncoding` over the first 1024 bytes last | tentative |
| 6 and 7 | A parent document's, an earlier visit's: not yet (frames, history) | |
| 8 | With `wholeLocalFile`, UTF-8 when the whole file is valid UTF-8 (`encoding::isUtf8`), as Firefox, Chrome and Ladybird read local files (`docs/research/HEADLESS_DOM.md`); no frequency detector is planned | tentative |
| 9 | `fallback`, the setting below | tentative |

- **1024 bytes, never a timer:** `prescanLength`, where the spec requires declarations to sit; a wait in milliseconds would read the clock (CLAUDE.md rule 10).

## The head scan (`html/head_scan.h`)

`scanHeadForEncoding(bytes, scripting)` finds the `<meta>` a page declares its encoding in by running our tokenizer over its bytes, as whatwg/html#6962 proposes and Blink, WebKit, Firefox and Ladybird look; the spec instead prescans 1024 bytes and lets a later meta change the encoding. Why, and the tests that disagree: `docs/research/LATE_META.md`.

- **How far:** every tag starting in the first 1024 bytes, counted in the page's bytes (CR LF two, so `Tokenizer::tagStartOffset` is mapped back); past them, while the tree builder would stay in the head and start no template.
- **The head's rules,** as the tree builder's: a start tag the head holds (`html`, `head`, `base`, `basefont`, `bgsound`, `link`, `meta`, `noframes`, `noscript`, `script`, `style`, `title`) keeps it; any other, text other than spaces, and `</head>`, `</body>`, `</html>`, `</br>` leave it. A noscript with scripting off follows "in head noscript". A tag name the known names lack is one the head cannot hold.
- **Text elements:** at a start tag the tokenizer switches as the tree builder does (`contentStateFor`, shared with fragment parsing), so a meta in a script, style or title is text. Foreign content is not followed, as in Ladybird's scanner.
- **A `<meta>`:** `charset` when it names an encoding, else `http-equiv` Content-Type's `content`, by `meta_charset.h`'s `encodingDeclaredBy`, which the tree builder's meta step uses too; one naming none leaves the scan going; the frameset modes ignore it. UTF-16 becomes UTF-8 and x-user-defined windows-1252 (`encodingForDeclaration`, shared with the prescan and change the encoding). A meta it missed reaches the tree builder, which ignores it with a warning (`tree-builder.md`).
- **Bytes as Latin-1:** each byte one code unit; markup is ASCII, which every encoding a meta can name reads alike.
- **Cost:** grows with the head's bytes, or 1 KB, plus the text up to the first tag past them; fed in chunks of 1024, so memory is the text not yet consumed. A `<plaintext>` ends it at once. Nothing kept after, nothing idle.

## The prescan (`html/prescan.h`)

`prescan(bytes)` is the spec's byte loop, its end condition the end of the bytes given; kept for XHR, whose spec asks for it, while pages use the head scan. `getUtf16XmlDeclarationEncoding` and `getXmlEncoding` serve both. `html/meta_charset.h`'s `extractEncodingFromMeta(content)` reads a `content` attribute's charset.

- **What it skips:** comments (`<!--` to the first `-->`, whose dashes may be the opening ones, so `<!-->` and `<!--->` end at once), every other tag's attributes, read and dropped (an end tag's too), and `<!`, `</`, `<?` up to `>`. Text in between is bytes: a `<meta>` inside a script's text counts, as in the spec.
- **A `<meta>`:** its first of each attribute name; `charset` names the encoding at once, `content` only beside `http-equiv="content-type"` and only if no charset came first. A name no encoding has passes that meta over. UTF-16 becomes UTF-8 and x-user-defined windows-1252: a page declaring either in ASCII bytes is not in it.
- **Attributes** as the spec's "get an attribute": names and values lowered A to Z only; quoted or unquoted values; an `=` before any name is part of the name.
- **Running out of bytes** anywhere is the spec's abort: then `getXmlEncoding(bytes)` reads a `<?xml ... encoding="...">` at the very start, a quoted label with no space or control inside. UTF-16 XML declarations (`<?x` in UTF-16, `getUtf16XmlDeclarationEncoding`) are checked before the loop.
- **Cost:** one pass over at most 1024 bytes, attribute names and values copied as they are read.

## The fallback setting (`html/html_settings.h`)

`html.fallbackEncoding`, step 9's encoding: windows-1252 by default, as the spec suggests for most locales and Firefox uses. A choice among the spec's names for windows-1252, UTF-8 and the encodings its locale table suggests (16 in all); any other is refused.

## The tokenizer (`html/tokenizer.h`)

The spec's state machine (§13.2.5), one `case` per state and one function per state, its section number and link above it, in the spec's order: all 84.

- **Pulled:** `appendInput(text)` and `closeInput()` feed it; `nextToken()` gives the next token, or nullptr when the input runs out first. The tree builder handles each token before asking again, so `switchTo(state)` lands between tokens. Every bit of state is a member, so it stops anywhere and resumes when more input arrives.
- **One token reused:** the token being built, its strings keeping their memory from tag to tag, and a second for a run of characters, handed out first when a tag ends it. After the end-of-file token, the end-of-file token again.
- **The appropriate end tag:** a start tag's name is kept when it is emitted; `setLastStartTagName` sets it for html5lib's tokenizer tests; fragment parsing leaves it empty, as the spec says (no end tag ends a raw text context). RCDATA's, RAWTEXT's and script data's less-than sign, end tag open and end tag name states are one function each, given the state to fall back to; the spec writes them out per kind.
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

## View source's document (`html/view_source.h`)

`buildSourceDocument(source, document)` gives a page's text as a document: `html`, a `head` holding `<meta name="color-scheme" content="light dark">` so the source follows the user's scheme (as Chromium's and Ladybird's), `body` and a `pre` holding the text as one node, built rather than parsed, so markup shows as text and a first line feed stays; an empty source leaves the `pre` empty. It marks the document as a view-source one (`dom::Document::isViewSource`), so the source's own sheet styles it (`css.md`). No spec defines it; Chromium, Firefox and Ladybird each generate one, laid out and painted as any page (`docs/research/VIEW_SOURCE.md`). The text comes from `decodeDocumentBytes` (`tree-builder.md`), so it is what the parser saw.

## Tests

- **`tests/html5lib_tokenizer_test.cpp`:** html5lib-tests' tokenizer tests, turned into plain lines at build time by `tools/convert_tokenizer_tests.py` (`build/third_party/html5lib_tokenizer/tests.txt`: quoted strings with `\uXXXX` escapes, attributes sorted, characters joined), compared line for line with what the tokenizer gives, errors with their positions, each input fed whole and in pieces of 1, 2 and 3 code units. 6820 tests, 7046 runs (xmlViolation is left out: it expects the infoset coercion). All 7046 pass; an initial state the converter names but the test does not know is an error.
- **`tests/tokenizer_test.cpp`:** the same tokens whatever the chunk sizes (references and the attribute exception among them), waiting mid-tag, text before a tag, duplicate attributes, disallowed processing instruction targets, the end of file repeated, a token reset between tags, a name read across a drop, positions past dropped text, no reporter, RCDATA ending at the start tag it emitted, a `</script>` inside `<!--<script>` kept as text, `<!-->` closing at once, `<SCRIPT>` double-escaping as `<script>`, a CDATA section opened once the tree builder allows it. **`tests/named_character_reference_matcher_test.cpp`:** the table sorted, every name found as itself, the longest name kept, refusals, values of one and two units. **`tests/input_stream_test.cpp`:** newlines across chunks, surrogate pairs split, lookahead, columns in code units, dropping. **`tools/test_convert_tokenizer_tests.py`**, **`tools/test_generate_entities.py`:** the converter's and the generator's own.
- **`tests/html5lib_encoding_test.cpp`:** html5lib-tests' encoding tests, fetched at a pinned commit by `tools/fetch_html5lib_tests.py` (`build.md`): 59, 22 and 1 records, each sniffed with windows-1252 as the fallback. 79 pass, the 7 with a `<meta>` past 1024 bytes among them; 3 (tests1.dat #55 to #57) put it in a script or style's text, which the spec's prescan reads and the head scan does not, and are listed as differing from the spec (whatwg/html#6962), checked to get windows-1252. The scripted test needs JS; the chardet folder has no answers.
- **`tests/prescan_test.cpp`:** meta forms, the pragma rule, first attributes winning, unknown labels, UTF-16 and x-user-defined, skipped constructs, running out mid-tag, UTF-16 and plain XML declarations.
- **`tests/head_scan_test.cpp`:** the first kilobyte, past it while the head is open, what leaves the head, a tag starting at byte 1023 and 1024 with and without CR LF, text elements, templates, noscript with and without scripting, framesets, the meta's attributes and character references, the UTF-16 and x-user-defined mapping, bytes running out.
- **`tests/meta_charset_test.cpp`:** quotes, ends, a `charset` without `=`, no escapes.
- **`tests/encoding_sniffing_test.cpp`:** the steps' order and confidences, the head scan in step 5, the XML declarations around it, the fallback's names and setting it by name.
- **`tests/parse_document_bytes_test.cpp`:** a page's bytes parsed: the byte order mark dropped, the meta's encoding, UTF-8 local files and the fallback, a character split across chunks; the same bytes decoded whole for view source, matching each.
- **`tests/view_source_test.cpp`:** markup and a first line feed kept as text in the pre, an empty source as an empty pre, the document marked as a view-source one.
