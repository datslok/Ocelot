# HTML

Covers: `src/html/`, `tools/fetch_html5lib_tests.py`, `tools/convert_tokenizer_tests.py`, `tools/test_convert_tokenizer_tests.py`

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

The spec's state machine (§13.2.5), one `case` per state and one function per state, its section number and link above it, in the spec's order. Substep 1 of three (`ROADMAP.md`): the data, tag, attribute, comment, DOCTYPE and processing instruction states. Character references, the states the tree builder switches to and CDATA sections come with substeps 2 and 3; until then `&` is text and `<![CDATA[` always a bogus comment, as outside foreign content.

- **Pulled:** `appendInput(text)` and `closeInput()` feed it; `nextToken()` gives the next token, or nullptr when the input runs out first. The tree builder handles each token before asking again, so `switchTo(state)` lands between tokens. Every bit of state is a member, so it stops anywhere and resumes when more input arrives.
- **One token reused:** the token being built, its strings keeping their memory from tag to tag, and a second for a run of characters, handed out first when a tag ends it. After the end-of-file token, the end-of-file token again.
- **Lookahead** (`<!--`, `DOCTYPE`, `[CDATA[`, `PUBLIC`, `SYSTEM`): `InputStream::lookahead` answers match, mismatch, or needs more input when what has arrived so far matches the word's start; the tokenizer then waits, the current character kept to read again.
- **Parse errors** go to the reporter given with `setErrorReporter`, with the line and column (UTF-16 code units, so a character past U+FFFF is two columns); none, and positions are never counted. html5lib places an error at the character just consumed and the end of input one past the last, with three exceptions the code follows: incorrectly-opened-comment at the next character (the markup declaration open state consumes nothing), cdata-in-html-content at the last of `[CDATA[`, and an end of file inside a processing instruction's data where its token was created.

### The input stream (`html/input_stream.h`)

- **Preprocessing:** CRLF and lone CR become LF as chunks arrive; a CR ending a chunk becomes LF at once and a LF starting the next is dropped, so nothing waits. A high surrogate ending a chunk waits for its partner; at the end of input it is read alone.
- **Input stream errors** (surrogates, noncharacters, controls but whitespace and NUL) are reported once per character, when a state first reads it: consumed, or looked at by the markup declaration open state, whose own error then follows. So they fall in the input's order among the tokenizer's.
- **Offsets are absolute** UTF-16 code units. Text already consumed is dropped at each `nextToken()` once 4096 units have gathered, keeping the line and column where it ends: memory grows with the text not yet consumed, and a position is counted from the last drop.

## Tests

- **`tests/html5lib_tokenizer_test.cpp`:** html5lib-tests' tokenizer tests, turned into plain lines at build time by `tools/convert_tokenizer_tests.py` (`build/third_party/html5lib_tokenizer/tests.txt`: quoted strings with `\uXXXX` escapes, attributes sorted, characters joined), compared line for line with what the tokenizer gives, errors with their positions. 6820 tests, 7046 runs (xmlViolation is left out: it expects the infoset coercion). 1979 runs pass; the 5067 others wait for substeps 2 and 3 (an initial state but data, or a `&` in the input), counted so the split must move as they land.
- **`tests/tokenizer_test.cpp`:** the same tokens whatever the chunk sizes, waiting mid-tag, text before a tag, duplicate attributes, the end of file repeated, a token reset between tags, positions past dropped text, no reporter. **`tests/input_stream_test.cpp`:** newlines across chunks, surrogate pairs split, lookahead, columns in code units, dropping. **`tools/test_convert_tokenizer_tests.py`:** the converter's strings, tokens and tests.
- **`tests/html5lib_encoding_test.cpp`:** html5lib-tests' encoding tests, fetched at a pinned commit by `tools/fetch_html5lib_tests.py` (`build.md`): 59, 22 and 1 records, each sniffed with windows-1252 as the fallback. 75 pass; 7 put their `<meta>` past 1024 bytes and are listed as waiting, each with the step that will pass it (6 for the tree builder's late meta, one, with a non-ASCII byte before its meta, for phase 4's re-parse), checked to still get windows-1252 so the list must shrink when they pass. The scripted test needs JS; the chardet folder has no answers.
- **`tests/prescan_test.cpp`:** meta forms, the pragma rule, first attributes winning, unknown labels, UTF-16 and x-user-defined, skipped constructs, running out mid-tag, UTF-16 and plain XML declarations.
- **`tests/meta_charset_test.cpp`:** quotes, ends, a `charset` without `=`, no escapes.
- **`tests/encoding_sniffing_test.cpp`:** the steps' order and confidences, the 1024-byte edge, the fallback's names and setting it by name.
