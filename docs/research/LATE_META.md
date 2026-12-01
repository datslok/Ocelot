# A late `<meta charset>`

Phase 2's late meta step (`ROADMAP.md`): a page whose encoding declaration sits past the prescan's first 1024 bytes. `ENCODING.md` holds the first look (sniffing, the prescan, the engines' decoders); this file adds the spec's change-the-encoding steps, how far four engines look and what they do with a meta found later, the tests, and the plan. Tags: **[read]** read in the spec, source or tests; **[inf]** inferred; **[unverified]** from a bug thread, not the landed code.

Sources, read Dec 1, 2026: the spec's [parsing chapter](https://html.spec.whatwg.org/multipage/parsing.html#changing-the-encoding-while-parsing) (§13.2.3.4, §13.2.6.4.4) **[read]**; [whatwg/html#6962](https://github.com/whatwg/html/issues/6962) and [PR #7205](https://github.com/whatwg/html/pull/7205) **[read]**; Blink's `html_meta_charset_parser.cc`, `text_resource_decoder.cc`, `html_meta_element.cc` and WebKit's `HTMLMetaCharsetParser.cpp` **[read]**; Ladybird's `HTMLParser.cpp`, `IncrementalDocumentParser.cpp`, `Rust/src/meta_charset_scanner.rs` and commit 0259d76775 (Nov 5, 2026) **[read]**; [Firefox bug 1701828](https://bugzilla.mozilla.org/show_bug.cgi?id=1701828) and `htmlparser.properties` **[read]**, its `nsHtml5StreamParser.cpp` not readable; WPT's [`html/syntax/charset/`](https://github.com/web-platform-tests/wpt/tree/master/html/syntax/charset) **[read]**; html5lib-tests' `encoding/tests1.dat` **[read]**.

## What the spec asks

**The meta step,** in "in head" (and so in "in body" and "after head", which hand `meta` to it): with no speculative parser, a `charset` attribute naming an encoding, or `http-equiv` Content-Type with a `content` the meta extraction algorithm reads, while the confidence is tentative, runs "change the encoding". No byte limit: a meta anywhere in the document counts **[read]**.

**[Change the encoding](https://html.spec.whatwg.org/multipage/parsing.html#change-the-encoding)** **[read]**:

1. The current encoding is UTF-16BE/LE: confidence certain, return (the new one is ignored).
2. The new encoding is UTF-16BE/LE: make it UTF-8.
3. The new encoding is x-user-defined: make it windows-1252.
4. The new encoding is the current one: confidence certain, return.
5. Every byte "up to the last byte converted by the current decoder" has the same Unicode interpretation in both: the UA may switch decoders on the fly; confidence certain, return.
6. Otherwise restart the navigation with the new encoding and confidence certain, re-parsed from memory where possible; a non-GET that cannot be: confidence certain, ignore it.

**Disputed since 2021.** Issue #6962 (Henri Sivonen, Firefox) proposes finding the declaration *before* parsing, with the real tokenizer and tree builder: every tag in the first 1024 bytes, and past them until the tree builder would leave the head or start a template; then the late meta text above goes. PR #7205 is still open: the editors want the text to describe what two of three engines do, with WPT tests, and objected to leaving scripting and SVG cases implementation-defined (Feb to Mar 2022). The spec text is unchanged as of Nov 27, 2026 **[read]**.

## How shipped engines do it

| | Blink | WebKit | Firefox 97 on | Ladybird (Nov 2026 on) |
|---|---|---|---|---|
| Finds the meta with | The real tokenizer over bytes read as Latin-1 | Same as Blink | The real tokenizer and tree builder | Its real tokenizer over bytes read as Latin-1, tracking head state |
| Looks until | Out of the head and past 1024 characters | Same | The start of `<body>` [unverified] | Out of the head (or a template) and past 1024 bytes |
| What leaves the head | Any tag but `script`, `style`, `meta`, `link`, `object`, `title`, `base` (and `html`, `head` starts); any end tag but those | Same | The tree builder's own state | The in-head and in-head-noscript rules: a tag the head can't hold, non-space text, `</head>`, `</body>`, `</html>`, `</br>` |
| Meanwhile | Decodes and parses at once; a meta found switches the decoder for later bytes only | Not read | Holds bytes and tree operations; a meta disagreeing with the guess discards them and rewinds (no reload) [unverified] | Holds the bytes: the parser starts once the scan is done |
| A meta after that | Ignored: the decoder's check is over, the element has no charset code | Not read | Ignored, console `EncMetaTooLate` | Change the encoding: on the fly when safe, else ignored with a debug line |
| Reload | Never | Not read | Only chardetng's late guess (`EncDetectorReload`) | Never (step 6 a FIXME) |

- **Blink:** `kBytesToCheckUnconditionally = 1024`. Text, comments and doctypes keep the head open, so a long head of only such tokens is scanned to its end. A meta with no valid encoding does not stop the scan. A BOM or HTTP charset skips it **[read]**.
- **Firefox before 97** reloaded the page for a meta past 1024 bytes ("strictly at one kilobyte since Firefox 4", bug comment 4). 97 extended its `file:` buffering to every page whose first 1024 bytes declare nothing (comment 10) **[read]**. Console messages: `EncMetaTooLate` ("...found too late... needs to be moved to the start of the head part of the document"), `EncMetaAfterHeadInKilobyte`, `EncSpeculationFailMeta` ("reparsed, because there were non-ASCII characters before the meta tag") **[read]**.
- **Ladybird's commit** fixed ljll.fr: UTF-8 with its meta at byte 1506 and non-ASCII in a comment before it, so switching on the fly was not safe and it showed "Ã©" for "é". XHR keeps the 1024-byte prescan, as its spec asks **[read]**.
- **Ladybird's safety check (step 5):** a decoder for the new encoding decodes every byte converted so far; the switch happens only when the text starts with what the parser already has (equals it at the end of input). Elsewhere a fast check counts the leading bytes below 0x80 but ESC (0x1B, which shifts ISO-2022-JP's state) **[read]**.

## Tests

**WPT `html/syntax/charset/`:** 35 reftests whose README says they test what Blink, WebKit and #6962 share, "not the spec as of September 2021"; Firefox's differing cases are in its own `testing/web-platform/mozilla/` folder **[read]**. A `match` test expects the meta to win, a `mismatch` one expects it ignored:

| Test | Meta | Expects | Spec's text |
|---|---|---|---|
| `after-1kb` | In the head, past 1 KB | Wins | Wins (all ASCII before) |
| `after-head-in-1kb` | After `</head>`, within 1 KB | Wins | Wins |
| `after-head-after-1kb` | After `</head>`, past 1 KB | Ignored | Wins: differs |
| `in-template-after-1kb`, `in-noscript-after-template-after-1kb`, `after-bogus-after-1kb` | Past 1 KB, after a template or a bogus tag | Ignored | Wins: differs |
| `in-script`, `in-style`, `in-title`, `in-comment` | Inside them | Ignored | The prescan finds the first three: differs |
| `in-svg`, `in-template`, `in-object` | Inside them, within 1 KB | Wins | Wins |
| `non-ascii-in-title-before`, `non-ascii-in-comment-before` | After non-ASCII, within 1 KB | Wins | Wins (the prescan) |

They run with `--dump png` (phase 3).

**html5lib `encoding/tests1.dat`** follows the spec's prescan **[read]**:

- **#48 to #53,** waiting now: the meta at bytes 2020 to 8165 behind long comments, in the head (implied), all ASCII before. Each way below passes them.
- **#54,** waiting: two `<script>`s holding 0xFE before the meta at byte 8317, still in the head. The spec's way needs step 6's re-parse; #6962's finds it before parsing.
- **#55 to #57,** passing now: a meta inside `<script>` (twice, one by `document.write`) and `<style type="text/plain">`, expected to win. The prescan finds them; the real tokenizer reads them as text, so #6962's way fails them, as WPT's `in-script` and `in-style` want.

## Where Ocelot stands

- **Bytes to text** happen apart from parsing: `sniffEncoding` (BOM, transport, the prescan of 1024 bytes), then the whole page decoded, then `parseDocument` on the text. Nothing calls them together yet: the html5lib test calls `sniffEncoding` alone; `--headless` (the next step) will.
- **The tree builder** inserts `meta` but has no encoding step, and no input that knows bytes (`tree-builder.md`).
- **Everything is in memory** until phase 4: no network, so holding bytes costs nothing extra, and step 6's re-parse "from memory" is possible today.

## Options

- **A. The spec's text:** the tree builder's meta step and change the encoding as written. Step 5 needs a decoder fed in pieces, so "the last byte converted" means something: decode ahead of the tokenizer by a chunk, keep the converted bytes to compare (Ladybird's check). Step 6 re-parses from the bytes in memory into a new document. Passes html5lib's 7 waiting and keeps #55 to #57; fails WPT's 7 "differs" rows. A stray meta deep in a body makes a whole page parse twice. Cost: the chunked decoder; the bytes kept until the parse ends.
- **B. #6962's scan, as Ladybird, replacing the prescan:** before parsing, our tokenizer over the bytes read as windows-1252 (the same as Latin-1 for every byte a tag is made of), tracking the head as Ladybird's scanner does, stops out of the head past 1024 bytes. A meta found later is ignored with a note (Blink, WebKit, Firefox). Passes html5lib's 7 waiting and every WPT row; #55 to #57 move to a list of spec-differs records (#6962). No re-parse, ever: phase 4's "late meta re-parses" line goes. Cost: one tokenizer pass over the head (a few KB [inf]), nothing kept; once pages stream (phase 4), parsing waits for the head, as Firefox and Ladybird do.
- **C. B past the first 1024 bytes only:** keep the spec prescan for the first KB, our tokenizer's scan after it. All 82 html5lib records pass; WPT's `in-script`, `in-style`, `in-title` still fail, and a meta in a `<script>` counts at byte 1000 but not 1100.

## The pick

B, the user's pick: the head scan in the prescan's place, the plain and UTF-16 XML declaration checks kept as Ladybird keeps them, html5lib's #55 to #57 listed as differing from the spec, each with #6962. Pieces in `ROADMAP.md`.
