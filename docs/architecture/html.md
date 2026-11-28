# HTML

Covers: `src/html/`, `tools/fetch_html5lib_tests.py`

The HTML spec's parsing (https://html.spec.whatwg.org/multipage/parsing.html), built in phase 2's order (`ROADMAP.md`). So far, the encoding sniffing algorithm: which encoding a page's bytes are in, before the tokenizer reads them. The decoders themselves are `encoding/`'s (`encoding.md`); the research behind both is `docs/research/ENCODING.md`.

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

## Tests

- **`tests/html5lib_encoding_test.cpp`:** html5lib-tests' encoding tests, fetched at a pinned commit by `tools/fetch_html5lib_tests.py` (`build.md`): 59, 22 and 1 records, each sniffed with windows-1252 as the fallback. 75 pass; 7 put their `<meta>` past 1024 bytes and are listed as waiting, each with the step that will pass it (6 for the tree builder's late meta, one, with a non-ASCII byte before its meta, for phase 4's re-parse), checked to still get windows-1252 so the list must shrink when they pass. The scripted test needs JS; the chardet folder has no answers.
- **`tests/prescan_test.cpp`:** meta forms, the pragma rule, first attributes winning, unknown labels, UTF-16 and x-user-defined, skipped constructs, running out mid-tag, UTF-16 and plain XML declarations.
- **`tests/meta_charset_test.cpp`:** quotes, ends, a `charset` without `=`, no escapes.
- **`tests/encoding_sniffing_test.cpp`:** the steps' order and confidences, the 1024-byte edge, the fallback's names and setting it by name.
