# Encoding

Covers: `src/encoding/`, `tools/fetch_encoding.py`, `tools/generate_encoding.py`, `tools/test_generate_encoding.py`

The WHATWG Encoding spec (https://encoding.spec.whatwg.org/): bytes to text and back, for pages, and later CSS, `TextDecoder` and URLs. A low layer (`docs/LAYOUT.md`), above `base/` only. Why our own code and not encoding_rs, and what other engines do: `docs/research/ENCODING.md`. Sniffing a page's encoding (the prescan) is `html/`'s (`html.md`).

## The spec's data

- **Fetched:** `tools/fetch_encoding.py` downloads `encodings.json` and `indexes.json` from the spec's repository at a pinned commit, each checked by SHA-256 (`build.md`), into `build/third_party/encoding/`. The data is BSD 3-Clause once copied into source code, as the spec says.
- **Generated:** `tools/generate_encoding.py <encodings.json> <indexes.json> <output folder>` writes two headers and their sources into `build/<preset>/generated/encoding/` at build time, included as `"encoding/encodings.h"` and `"encoding/single_byte_indexes.h"`:
  - `enum class Encoding`, one value per encoding in the spec's order, named from its name: parts in lower camel case, an underscore where two runs of digits would touch (`ISO-8859-2` is `iso8859_2`, `x-user-defined` is `xUserDefined`, `UTF-16BE` is `utf16be`).
  - `encodingNames`, the spec's spelling by value; `labels`, every label with its encoding, sorted by bytes; `encodingCount` (40), `labelCount` (228), `longestLabel` (19).
  - `singleByteIndex(encoding)`: the 28 legacy single-byte encodings' indexes, 128 UTF-16 units each for bytes 0x80 to 0xFF, 0 where the index has none; `nullptr` for every other encoding. Each index is named as its encoding in lowercase, but ISO-8859-8-I reads ISO-8859-8's, as the spec says, so 27 tables are written: 6912 bytes.
  - **Checked before writing:** names, C++ names and labels each unique; every label lowercase ASCII without whitespace, the form the lookup compares against; each single-byte index present, 128 long, every code point between 1 and U+FFFF (so one unit, and 0 free to mean none). A failure stops the build.

## Labels (`encoding/get_encoding.h`)

- **`getEncoding(label)`** is the spec's "get an encoding": strip ASCII whitespace, lowercase, binary search; nothing when no encoding has the label.
- **Any length is safe:** a label longer than `longestLabel` fails before it is copied, so the lowercase copy sits in a fixed 19-byte buffer whatever a page sends.
- **`encodingName(encoding)`** is the spec's spelling ("UTF-8", "windows-1252"), what `document.characterSet` will return.

## The BOM sniff (`encoding/bom_sniff.h`)

`bomSniff(start)` gives the encoding a byte order mark names and its length to skip: `EF BB BF` UTF-8 (3), `FE FF` UTF-16BE (2), `FF FE` UTF-16LE (2). The spec peeks three bytes, waiting for them: the caller passes the stream's first three bytes, or the whole stream when it is shorter. UTF-32's little-endian mark reads as UTF-16LE, as the spec has no UTF-32.

## Decoders (`encoding/decoder.h`)

- **`Decoder`** is one encoding's decoder in the "replacement" error mode: `decode(bytes, out)` appends one chunk's text, `finish(out)` ends the stream. Each error becomes U+FFFD and decoding goes on: it never throws on page content.
- **Output is UTF-16 (`std::u16string`),** what the DOM and JS keep, as in Chromium, WebKit, Firefox and Ladybird; code points would cost 4 bytes a character while parsing (`docs/research/ENCODING.md`, "Options").
- **Chunks:** network data arrives in pieces and a character can be split across two; each decoder keeps its state between calls, so the cost is one pass over the bytes and no chunk is read twice.
- **Reusable:** after `finish` a decoder starts a new stream cleanly.

## UTF-8 (`encoding/utf8_decoder.h`)

- **`Utf8Decoder`** is the spec's UTF-8 decoder (https://encoding.spec.whatwg.org/#utf-8-decoder); `utf8Decode(bytes)` drops one leading byte order mark, `utf8DecodeWithoutBom(bytes)` keeps it as U+FEFF, as the spec's two hooks. `isUtf8(bytes)` says whether a whole buffer decodes without one error, writing nothing: the decoder's handler is one template, called with what to do for a code point and for an error.
- **Broken bytes:** each becomes U+FFFD, one per maximal subpart (the longest start that could still have been valid), the count Chromium, Firefox and the Unicode Standard give. The byte that broke a sequence is read again, as it may start the next character. Overlong forms (`C0 AF` for `/`), surrogates (U+D800 to U+DFFF) and values past U+10FFFF are refused by one range check on the second byte, which the lead byte narrows (`E0`: `A0`-`BF`, `ED`: `80`-`9F`, `F0`: `90`-`BF`, `F4`: `80`-`8F`).
- **State:** the spec's five values (code point so far, bytes seen, bytes needed, lower and upper boundary). A finished code point is a scalar value, written as one unit or a surrogate pair (`base::appendUtf16`).
- **Differs from the spec once:** at the end of the stream the spec clears only bytes needed, since its decoder lives for one stream. `finish` clears all five, so a reused decoder never waits for a byte that will not come.
- **Not yet:** a fast path for runs of ASCII, as WebKit's word-at-a-time copy; measure first.

## The other decoders

`makeDecoder(encoding)` (`encoding/make_decoder.h`) is the spec's "get a decoder"; `decode(bytes, fallback)` its "decode": a byte order mark wins over the fallback and is dropped, then the whole buffer is decoded.

| Decoder | Does |
|---|---|
| `SingleByteDecoder` | ASCII as itself, other bytes through the encoding's index, a hole as U+FFFD; no state |
| `Utf16Decoder` | UTF-16BE or LE: two bytes a code unit; a leading surrogate waits for a trailing one, else U+FFFD and the unit is taken again (the spec restores its two bytes, which make the same unit); a trailing surrogate alone is U+FFFD; an odd byte or a leading surrogate open at the end is one U+FFFD |
| `XUserDefinedDecoder` | ASCII as itself, other bytes to U+F780 + byte - 0x80, so scripts reading binary data as text get each byte back |
| `ReplacementDecoder` | One U+FFFD for a stream with any bytes, then nothing: encodings that let a server and a browser read different text never show |
| The CJK encodings | **Differs from the spec until phase 4** builds GBK, gb18030, Big5, EUC-JP, ISO-2022-JP, Shift_JIS and EUC-KR (`ROADMAP.md`): ASCII as itself, every other byte U+FFFD, so such a page still shows its ASCII text |

## Tests

- **`tests/get_encoding_test.cpp`:** 40 encodings and 228 labels; labels sorted, lowercase, unique; the spec's traps (`latin1` and `ascii` are windows-1252, `utf-16` is UTF-16LE, `iso-2022-kr` is replacement); every label in capitals; ASCII whitespace stripped but not vertical tab or no-break space; unknown, empty, NUL-holding and overlong labels; names.
- **`tests/bom_sniff_test.cpp`:** each mark, a stream of just the mark, near misses, UTF-32LE.
- **`tests/utf8_decoder_test.cpp`:** each length's edges, the Unicode Standard's maximal-subpart example, overlongs, surrogates, chunks, reuse, one BOM dropped, and every scalar value round-tripped through `base::encodeUtf8`.
- **`tests/single_byte_decoder_test.cpp`:** which encodings are single-byte; all 256 bytes of each of the 28 against `indexes.json` as downloaded, read by the test's own small reader rather than through the generator; a few entries by hand.
- **`tests/utf16_decoder_test.cpp`:** both byte orders, a pair split at every byte across two chunks, lone surrogates of each kind, what is open at the end, reuse.
- **`tests/make_decoder_test.cpp`:** every encoding has a decoder and each its own; the CJK stand-in; a byte order mark winning in `decode`; x-user-defined's range; replacement's one error a stream, none for an empty one.
- **`tools/test_generate_encoding.py`:** C++ names, reading the groups in order, each check, labels written sorted; single-byte names, ISO-8859-8-I's shared index, each refusal, each table written once and pointed to by encoding.
