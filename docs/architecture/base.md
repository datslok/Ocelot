# Base

Covers: `src/base/`

The lowest layer (`docs/LAYOUT.md`): small pieces every other folder may use, with no dependencies of its own. So far: UTF-8.

## UTF-8 (`base/utf8.h`)

Bytes to code points and back, to the WHATWG Encoding spec: https://encoding.spec.whatwg.org/#utf-8-decoder and #utf-8-encoder.

| Name | Does |
|---|---|
| `Utf8Decoder::decode(bytes, out)` | Decodes one chunk, appending code points to `out`; a sequence the chunk ends inside stays open for the next chunk |
| `Utf8Decoder::finish(out)` | End of the stream: a sequence still open becomes one U+FFFD; the decoder is then ready for a new stream |
| `decodeUtf8(bytes)` | A whole buffer at once |
| `appendUtf8(codePoint, out)`, `encodeUtf8(codePoints)` | Code points to bytes |

**Broken bytes never stop decoding.** Each becomes U+FFFD, one per maximal subpart (the longest start that could still have been valid), the count Chromium, Firefox and the Unicode Standard give. The byte that broke a sequence is read again, as it may start the next character. Overlong forms (`C0 AF` for `/`), surrogates (U+D800 to U+DFFF) and values past U+10FFFF are refused by one range check on the second byte, which the lead byte narrows (`E0`: `A0`-`BF`, `ED`: `80`-`9F`, `F0`: `90`-`BF`, `F4`: `80`-`8F`).

**Chunks:** network data arrives in pieces, and a character can be split across two. The decoder keeps the spec's five values between calls (code point so far, bytes seen, bytes needed, lower and upper boundary), so the cost is one pass over the bytes and no chunk is read twice.

**Differs from the spec once:** at the end of the stream the spec clears only bytes needed, since its decoder lives for one stream. `finish` clears all five, so a reused decoder never waits for a byte that will not come.

**The encoder takes scalar values only:** a surrogate or a value past U+10FFFF is the caller's mistake and throws `std::invalid_argument`, as the spec's callers turn those into U+FFFD first.

**Output is code points (`std::u32string`):** what fonts (`cmap`), shaping and line breaking need. It lives only until the next step has read it. How the DOM and JS store strings (likely 8-bit or UTF-16, as JS strings are UTF-16) is decided with phase 2's research; that output will come from the same state machine.

Not yet: a fast path for runs of ASCII (measure first), and stripping a byte-order mark (with encoding sniffing, phase 2).
