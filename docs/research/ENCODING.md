# Encoding sniffing and decoders

How a page's bytes become text: what the Encoding and HTML specs require, how much of the web needs which encoding, how Firefox, Chromium, WebKit, Ladybird and Servo do it, the tests, and the options for Ocelot. Read on Nov 28, 2026. Marked **[inf]**: a reading of the cited source, not something it states. Short links: E = [Encoding](https://encoding.spec.whatwg.org/), P = [HTML parsing](https://html.spec.whatwg.org/multipage/parsing.html).

## What the Encoding spec defines

- **40 encodings, 228 labels**, and "user agents must not support any other encodings or labels" (E#names-and-labels, counted from `encodings.json`). Every encoding but UTF-8 is "legacy"; authors must use UTF-8.
- **Groups:** UTF-8; 28 legacy single-byte (IBM866, ISO-8859-2 to -16, KOI8-R/U, macintosh, windows-874, windows-1250 to 1258, x-mac-cyrillic); Chinese (GBK, gb18030, Big5); Japanese (EUC-JP, ISO-2022-JP, Shift_JIS); Korean (EUC-KR); and replacement, UTF-16BE, UTF-16LE, x-user-defined.
- **Traps in the labels:** `latin1`, `iso-8859-1` and `ascii` are labels of windows-1252, so byte 0x80 is U+20AC (E#note-latin1-ascii). `utf-16`, `unicode` and `ucs-2` mean UTF-16LE. GBK decodes with gb18030's decoder.
- **Two that are not tables:** x-user-defined maps a byte above 0x7F to U+F780 + byte − 0x80; replacement (labels such as `iso-2022-kr`, `hz-gb-2312`) gives one error and stops, against attacks that rely on a server and a client reading different encodings.
- **Get an encoding** (E#concept-encoding-get): strip ASCII whitespace, match ASCII case-insensitively, or fail.
- **BOM sniff** (E#bom-sniff): `EF BB BF` UTF-8, `FE FF` UTF-16BE, `FF FE` UTF-16LE. **Decode** (E#decode): a BOM beats the fallback encoding and is dropped, then the decoder runs in replacement mode (U+FFFD per error). The BOM is "more authoritative than anything else", even over HTTP.
- **Error modes:** decoders "replacement" or "fatal"; encoders "fatal" (URL query strings) or "html" (forms write `&#N;`). UTF-16 and replacement have no encoder: their output encoding is UTF-8 (E#get-an-output-encoding).
- **Streams:** an I/O queue with read, peek and restore; a decoder needs only to unread the current byte plus a one-byte buffer (E#implementation-considerations). Multi-byte decoders must not swallow an ASCII byte after a bad sequence.
- **Licence:** spec CC BY 4.0; portions copied into source code BSD 3-Clause.

### The index data

`indexes.json` (530213 bytes) holds every table; each `index-<name>.txt` is `pointer TAB code point`.

| Index | Slots | Entries | Used by |
|---|---|---|---|
| 28 single-byte | 128 each | 83 (iso-8859-6) to 128 | Single-byte decoders and encoders; ISO-8859-8-I shares ISO-8859-8's |
| jis0208 | 11280 | 7724 | EUC-JP, Shift_JIS, ISO-2022-JP |
| jis0212 | 8836 | 6067 | EUC-JP decoder only |
| euc-kr | 23940 | 17048 | EUC-KR |
| gb18030 | 23940 | 23940 | GBK, gb18030, plus 207 ranges with "trivial limit checks" |
| big5 | 19782 | 18590 (1713 above U+FFFF) | Big5 |

- **Sizes [inf]:** the single-byte tables are 28 × 128 × 2 bytes, about 7 KB. The five CJK indexes are 87778 slots, about 176 KB as 16-bit values; Big5's 1713 supplementary-plane entries need a side table or a bit.

## What the HTML spec adds

**The encoding sniffing algorithm** (P#encoding-sniffing-algorithm), with a confidence of tentative or certain:

| Step | Source | Confidence |
|---|---|---|
| 1 | BOM | certain |
| 2 | User override (optional) | certain |
| 3 | May wait for more bytes: example "500ms or 1024 bytes"; declarations must sit in the first 1024 bytes | |
| 4 | Transport layer (`Content-Type` charset) | certain |
| 5 | Prescan of the first 1024 bytes (optional, encouraged) | tentative |
| 6 | A same-origin parent document's encoding, unless UTF-16 | tentative |
| 7 | What the browser knows (an earlier visit) | tentative |
| 8 | Autodetection (frequency analysis, the URL); discouraged for network pages, UTF-8 detection useful for local files | tentative |
| 9 | An implementation-defined default, from the locale table below | tentative |

- **The prescan** (P#prescan-a-byte-stream-to-determine-its-encoding): a byte loop that skips comments, `<!`, `</`, `<?` and other tags' attributes, and reads `<meta>`'s `charset`, or `http-equiv="content-type"` with `content` (parsed by the meta extraction algorithm: single quotes allowed, no escapes). Before the loop, a UTF-16 XML declaration in bytes; when it runs out, "get an XML encoding" on the same bytes. **A meta saying UTF-16 becomes UTF-8; x-user-defined becomes windows-1252.** Browsers "should not use a pre-scan algorithm that returns different results".
- **Locale defaults** (the intersection of Windows', Chrome's and Firefox's): windows-1256 ar, fa; windows-1254 az, ku, tr; windows-1251 ba, be, bg, kk, ky, mk, ru, sah, sr, tg, tt, uk; windows-1250 cs, hr, sk; ISO-8859-7 el; windows-1257 et, lt, lv; windows-1255 he; ISO-8859-2 hu, pl, sl; Shift_JIS ja; EUC-KR ko; windows-874 th; windows-1258 vi; GBK zh-Hans, zh-CN, zh-SG; Big5 zh-Hant, zh-HK, zh-MO, zh-TW; **windows-1252 everywhere else**.
- **Changing the encoding while parsing** (P#change-the-encoding): a `<meta>` met by the tree builder "in head" while the confidence is tentative. UTF-16 now: ignore. Same encoding: certain. If every byte so far reads the same in both, switch decoders on the fly; otherwise restart the navigation with the new encoding, certain (not for a non-GET request).
- **Preprocessing** (P#preprocessing-the-input-stream): CRLF and lone CR become LF before tokenizing; surrogates, noncharacters and controls are parse errors, not changes. The tokenizer reads code points.
- **Fetch's legacy extract an encoding** (https://fetch.spec.whatwg.org/#legacy-extract-an-encoding): the MIME type's `charset` through "get an encoding", else the fallback.

## How much of the web needs what

| Encoding (as labelled, [W3Techs](https://w3techs.com/technologies/overview/character_encoding), Nov 2026) | Sites |
|---|---|
| UTF-8 | 99.1% |
| ISO-8859-1 + windows-1252 + US-ASCII (all windows-1252 by the spec [inf]) | about 1.0% |
| windows-1251, EUC-JP | 0.1% each |
| Shift_JIS, EUC-KR, windows-1250, GB2312, Big5 and some 40 others | below 0.1% each |

- **Unlabeled pages are common, mostly in frames [inf]:** Chrome's `CharsetAutoDetection` fires on 12.26% of page loads ([chromestatus](https://chromestatus.com/metrics/feature/timeline/popularity/5243)). TextDecoder runs on 45% and TextEncoder on 58% of loads (UTF-8 only).
- **Firefox telemetry** for unlabeled non-ASCII HTML (Firefox 86, [hsivonen.fi](https://hsivonen.fi/encoding-telemetry/)): 79% turned out to be UTF-8 (12.7% seen in the first KB, 66.6% only at the end); 19.3% were guessed from the first KB; about 1.4% changed their guess at the end and reloaded [inf]. "When the content is not actually UTF-8, the decision is almost always made from the first kilobyte."
- **The encoding menu** is unused in over 99.9% of sessions in its heaviest locale (Traditional Chinese) ([hsivonen.fi](https://hsivonen.fi/encoding-menu/)).

## How shipped engines do it

| | Firefox | Blink | WebKit | Ladybird | Servo |
|---|---|---|---|---|---|
| Decoders | encoding_rs (own, Rust) | Own for UTF-8, UTF-16, Latin1, CJK; ICU for other single-byte | Own for most; ICU for 16 single-byte | encoding_rs through C | encoding_rs |
| Waits before tree building | 1024 bytes, holds tree building until a meta or `<body>` | No wait; a later meta switches the decoder for later bytes | Buffers until the head check ends | Scans what has arrived | 1024 bytes or 1 s |
| Meta search | Prescan, then the tree builder | The real tokenizer, until the first non-head tag after 1024 characters | Same as Blink | Tokenizes as the parser will ([whatwg/html#6962](https://github.com/whatwg/html/issues/6962)) | Spec prescan |
| Late meta | Holds bytes until `<body>`, rewinds (Firefox 97) | Scans until out of head past 1 KB, then ignored | Same as Blink | Scans until out of head past 1 KB (Nov 2026) | Ignored |
| Detector | chardetng (Firefox 73) | CED | ICU, off by default | chardetng | chardetng |
| Fallback | windows-1252, the TLD through chardetng | By TLD (about 45), else the setting | The setting | UTF-8 | UTF-8 |
| Tokenizer input | UTF-16 | 8-bit or 16-bit per segment | 8-bit or 16-bit per segment | UTF-16, may store Latin-1 | UTF-8 |

Sources: [Blink text_resource_decoder.cc](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/html/parser/text_resource_decoder.cc), [html_meta_charset_parser.cc](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/html/parser/html_meta_charset_parser.cc), [WebKit TextResourceDecoder.cpp](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/loader/TextResourceDecoder.cpp), [Ladybird HTMLEncodingDetection.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWeb/HTML/Parser/HTMLEncodingDetection.cpp), [Servo encoding.rs](https://github.com/servo/servo/blob/main/components/script/dom/servoparser/encoding.rs), [Firefox bug 1701828](https://bugzilla.mozilla.org/show_bug.cgi?id=1701828).

- **Late metas in detail:** `LATE_META.md`.
- **Late metas, Firefox:** from Firefox 4 to 96 a meta after the first KB reloaded the page; Firefox 97 keeps the first 1024 bytes and holds tree building, so a meta later in `<head>` rewinds instead. Chromium and WebKit look until `<body>` or 1024 bytes, whichever is later (bug 1701828, comment 5). Firefox's console names each case (`EncMetaTooLate`, `EncMetaUtf16`, `EncDetectorReload`, ...: [htmlparser.properties](https://searchfox.org/mozilla-central/source/dom/locales/en-US/chrome/layout/htmlparser.properties)).
- **Ladybird gave up its own decoders** for encoding_rs (by June 2026); **Blink and WebKit replaced ICU for CJK** with their own spec-following codecs. WebKit's bug 216253 builds the Big5, jis0208 and jis0212 tables at run time from ICU, saving 146240 bytes of binary for about 1 ms per table ([bug 216253](https://bugs.webkit.org/show_bug.cgi?id=216253)).
- **UTF-8 fast paths:** Blink scans for the first non-ASCII byte, then simdutf on x86-64 behind a flag; WebKit copies ASCII a machine word at a time; both emit 8-bit strings when every character is at most U+00FF.

### encoding_rs (Firefox 56 on, [hsivonen.fi](https://hsivonen.fi/encoding_rs/), [README](https://github.com/hsivonen/encoding_rs))

- **One set of tables:** encoders search the decoders' tables, linearly where needed, because legacy encoding only runs for form submission and URL queries. Firefox's binary shrank despite adding UTF-8 paths. Optional encode tables would add 176 KB; Firefox uses none.
- **Speed, UTF-8 to UTF-16 on Haswell, English:** 2.79 × uconv, 8.57 × ICU, 3.65 × kernel32, 3.66 × WebKit; Arabic 2.47, 2.68, 1.26, 1.77. Pure-ASCII UTF-8 runs at about two thirds of `memcpy`. Talos with and without SIMD: "Nothing awesome... Nothing terrible".
- **API:** the caller owns both buffers, nothing allocates; each call ends `InputEmpty`, `OutputFull` or `Malformed`; a surrogate pair is never split across calls; "max length" functions give worst-case output size (fixed four times since, so worth hard tests [inf]).
- **Tests:** every entry of every index against expectations made apart from the code; all of WPT's encoding tests but the streams; fuzzed.

### chardetng ([hsivonen.fi](https://hsivonen.fi/chardetng/), [GitHub](https://github.com/hsivonen/chardetng))

- **Runs only** with no BOM, no charset in HTTP and no meta in the first 1024 bytes; guesses from those bytes and the TLD, guesses again at the end of the file and reloads if it changed. `.jp` uses a Japanese-only detector; `.in` and `.lk` none.
- **Rules out rather than matches:** one decoding error or one C1 control disqualifies an encoding; single-byte ones are scored on letter-pair frequencies from Wikipedia. It never guesses UTF-8 for network pages (sites must label it), only for `file:`.
- **Size and accuracy against Chromium's CED:** 62 KB against 226 KB, 42% slower. Titles: GBK 88% (CED 95%), Big5 95% (94%). Long documents below 98% correct: 8 language/encoding pairs against CED's 29.
- **Fallback before it:** Firefox picked by UI locale, then from Firefox 28 by TLD; Firefox 79 removed both (bug 1603712), leaving windows-1252 plus the detector.

## Tests

| Suite | What | Count | Needs |
|---|---|---|---|
| [html5lib-tests `encoding/`](https://github.com/html5lib/html5lib-tests/tree/master/encoding) | The prescan: `#data` bytes, `#encoding` expected | 59 + 22 + 1 Yahoo JP; 1 more scripted | A parser alone |
| [WPT `html/syntax/charset/`](https://github.com/web-platform-tests/wpt/tree/master/html/syntax/charset) | Meta after 1 KB, in comments, scripts, SVG, templates, titles; quoting; non-ASCII before the meta | About 35 reftests | `--dump png` (phase 3); follows Blink and WebKit, not the 2021 spec |
| [WPT `encoding/`](https://github.com/web-platform-tests/wpt/tree/master/encoding) | TextDecoder and TextEncoder APIs, single-byte decoders, BOMs, `sniffing.html` (windows-1252 fallback) | About 200 files | JS (phase 6) |
| WPT `encoding/legacy-mb-*` | Every CJK pointer as `<span data-cp=... data-bytes=...>` pages, plus form and URL encoding | 253 files | Page tests could run on spans without JS [inf] |

- html5lib's expected answers: windows-1252 35, iso-8859-2 33, utf-8 11, euc-jp 2. Some records pass 1024 bytes, so the limit is tested [inf].

## Options for Ocelot

**What the decoder hands the tokenizer.**

| | UTF-16 (`char16_t`) | Code points (`char32_t`, as `decodeUtf8` now) | UTF-8 |
|---|---|---|---|
| For | What the DOM and JS keep (our conventions); text goes into the DOM unchanged; Blink, WebKit, Ladybird, Firefox | Tokenizer reads code points directly | Half the memory for ASCII; Servo |
| Against | Surrogate pairs to read (`base::codePointAt` exists) | 4 bytes a character: a 1 MB page costs 4 MB while parsing | Converted at every DOM and JS boundary |

An 8-bit form for Latin-1 text (Blink, WebKit) is a later saving for the DOM's strings, not for the decoder.

**How many encodings now.**

- **Small:** UTF-8, windows-1252, BOM and UTF-16: what html5lib's tests and nearly every page need.
- **Middle:** all 40 decoders' labels, the 28 single-byte tables (7 KB), UTF-16, x-user-defined, replacement; CJK later. Every label resolves; a CJK page shows U+FFFD until its decoder lands [inf].
- **Everything:** CJK too (176 KB of tables, about 0.3% of sites [inf]), plus encoders. Encoders have no caller until URLs and forms (phase 4).

**When a late meta arrives.**

- **The spec:** switch on the fly when safe, else restart the navigation: needs navigation (phase 4).
- **Firefox 97:** hold tree building until a meta or `<body>`, then rewind: most correct, the most machinery.
- **Ladybird:** switch on the fly when safe, else ignore, with a note: fits a parser that has no navigation yet.

**Detection.** Without a detector, unlabeled legacy pages read in windows-1252 (or a locale default); Firefox found such guesses are almost always settled in the first KB. A detector costs about 62 KB and its own research; the spec discourages it for network pages.

**Rule 10 (determinism):** Servo's 1 s wait reads the clock; a wait by byte count (1024 or the end of the stream) does not.
