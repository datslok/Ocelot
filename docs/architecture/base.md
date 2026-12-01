# Base

Covers: `src/base/`

The lowest layer (`docs/LAYOUT.md`): small pieces every other folder may use, with no dependencies of its own. So far: the UTF-8 encoder, ASCII and UTF-16 helpers, HTML integer parsing, rects, damage, the pixel buffer, CRC-32, byte views, the direct-mapped cache, hashing and the sRGB curve.

## UTF-8 (`base/utf8.h`)

Code points to bytes, the WHATWG Encoding spec's UTF-8 encoder (https://encoding.spec.whatwg.org/#utf-8-encoder): `appendUtf8(codePoint, out)` and `encodeUtf8(codePoints)`. Decoding is `encoding/`'s (`docs/architecture/encoding.md`).

**The encoder takes scalar values only:** a surrogate or a value past U+10FFFF is the caller's mistake and throws `std::invalid_argument`, as the spec's callers turn those into U+FFFD first.

**From UTF-16:** `encodeUtf8(codeUnits)` joins surrogate pairs and writes a lone surrogate as U+FFFD, as WebIDL turns a DOMString into a USVString. The DOM's tree printer uses it (`dom.md`).

## ASCII (`base/ascii.h`)

Infra's ASCII helpers, never the C locale (whose answers for bytes past 127 vary): `isAsciiAlphanumeric`, `asciiLower`, `asciiUpper`, `isAsciiWhitespace` (TAB, LF, FF, CR, SPACE), `stripAsciiWhitespace` and `equalsIgnoringAsciiCase`. Code point forms of the tests and `asciiLower` take `char32_t`, with `isAsciiAlpha`, `isAsciiUpperAlpha`, `isAsciiLowerAlpha` and `isAsciiDigit`, for text read as code points; `equalsIgnoringAsciiCase` also on UTF-16 (`std::u16string_view`: the tokenizer's processing instruction targets, the tree builder's `type=hidden`), where a surrogate is never A to Z; a caller passing `asciiLower` as a function wraps it in a lambda, as the overloads make the name ambiguous. Used by setting keys, encoding labels, the prescan, the tokenizer and the tree builder; tested through them (`tests/tree_builder_test.cpp`, `tests/settings_visitor_test.cpp`, `tests/get_encoding_test.cpp`, `tests/meta_charset_test.cpp`, `tests/html5lib_tokenizer_test.cpp`).

## UTF-16 (`base/utf16.h`)

Reading the code points of UTF-16 text in place, as the line breaker and the shaper take it, and writing them.

- **`codePointAt(text, position)`** gives the `CodePointRead` there, its code point and its `length` in code units: 2 for a high surrogate before a low one, else 1.
- **A surrogate alone is read as itself,** so each caller decides what it means: the line breaker classes it (SG), the shaper draws U+FFFD.
- **`isHighSurrogate`, `isLowSurrogate`, `isSurrogate`:** the ranges D800 to DBFF, DC00 to DFFF, and both.
- **`appendUtf16(codePoint, out)`** writes one unit below U+10000, else a surrogate pair.
- **`replacementCharacter`:** U+FFFD, what broken or forbidden input becomes (the UTF-16 decoder, CSS preprocessing and escapes).
- **Tests** (`tests/utf16_test.cpp`): BMP characters, the first and last pairs, each kind of lone surrogate, the ranges' edges, writing units and pairs.

## Integers (`base/integer_parsing.h`)

HTML's rules for parsing integers and non-negative integers (common microsyntaxes), on UTF-16 attribute values: `parseInteger` and `parseNonNegativeInteger`, null for the spec's error.

- **The spec's steps:** leading ASCII whitespace, one `-` or `+`, then the digits up to the first other character (`5px` is 5); nothing to read is an error.
- **Clamped:** past int64's range the value stays at its limit, as Chromium clamps to int; callers compare it against small numbers (a select's display size), so no answer changes.
- **Tests** (`tests/integer_parsing_test.cpp`): whitespace, signs, trailing text, each error, the clamp both ways, negatives refused.

## Rects (`base/rect.h`)

`Rect` is whole pixels: `x`, `y` its top-left corner (y grows downward), `width`, `height`; empty when either is 0 or less. `intersection`, `boundingBox` (an empty rect is left out), `overlapsOrTouches` (sharing part of an edge counts, meeting at a corner does not), `area`. It prints as `{x, y, widthxheight}` through `std::format`, so failed tests show rects.

**Edges saturate:** rects will come from page layout, which is untrusted, so `right()`, `bottom()` and every edge sum are computed in 64 bits and clamped to the `int` range rather than wrapping.

## Damage (`base/damage.h`)

The rects changed since the picture was last shown, so only they are copied to the screen. `add` merges a rect with every kept one it overlaps or touches, into their bounding box, again until none is reached; past `maxRects` (8) all become one box. `take` hands them over and leaves none. Kept in the order added (rule 10).

Why so: Chromium's software path copies one damage rect a frame, Firefox simplifies a region to a few rects (`docs/research/WINDOW.md`, "Damage"). A few rects keep two small far-apart changes (a caret and a clock) from copying the whole window between them, and merging stays cheap: its cost grows with the rects kept, never the window.

## The pixel buffer (`base/pixel_buffer.h`)

The picture the engine draws into: rows top-down with no padding, one `Pixel` (`std::uint32_t`, `0x00RRGGBB`, built with `rgb(r, g, b)`) each. That is SDL's `XRGB8888` and a 32-bit Windows bitmap's byte order on a little-endian machine, so the screen takes it unconverted. It is the engine's own, never SDL's, so a hidden window, a headless run and a screenshot read the same pixels.

| Name | Does |
|---|---|
| `PixelBuffer(width, height)`, `resize` | Black and wholly damaged; a side below 0 or past `maxPixelBufferSide` (16384) throws `std::invalid_argument` |
| `fill(rect, color)` | Fills the part inside the buffer and records that part as damage |
| `changeRow(x, y, width)` | Those pixels of a row to change, recorded as damage first, so no change goes unshown; outside the buffer throws `std::out_of_range`, as callers clip |
| `shift(dx, dy)` | Moves every pixel by dx, dy in place, as `ScrollWindowEx`: a `memmove` a row, rows taken from the bottom when moving down so each is read before it is overwritten; pixels uncovered keep what they held for the caller to paint; past an edge nothing moves. The whole buffer is damage |
| `pixel(x, y)`, `row(y)` | Reading; outside the buffer throws `std::out_of_range` |
| `takeDamage()` | The changed rects since the last call |

**Cost:** 4 bytes a pixel, 8.3 MB at 1920 by 1080; a fill touches only its rect; a shift moves the pixels kept once.

## CRC-32 (`base/crc32.h`)

`crc32(bytes, crc)`: the checksum ending every PNG chunk (and gzip's and ZIP's): the reflected polynomial `0xEDB88320`, starting from all ones and inverted at the end; pass a previous result to continue over more bytes. One look-up per byte in a 256-entry table made at compile time. Tests (`tests/checksum_test.cpp`): `"123456789"` gives the standard check value `0xCBF43926`, `"IEND"` the CRC every PNG ends with, and two pieces give the whole.


## Byte views (`base/byte_view.h`)

`ByteView`: bytes someone else owns (a `std::span`, no copy), read as big-endian numbers, as fonts and PNG store them: `u8`, `u16`, `i16` (two's complement, by `std::bit_cast`), `u32`, each built from single bytes, never a cast pointer (unaligned reads are undefined in C++).

- **One check bad input can fail:** `slice(offset, length)` and `sliceFrom(offset)` give nothing when any byte lies outside. Both are 64-bit, and the offset is compared first, so an offset and length from a file cannot wrap around when added.
- **Slice, then read freely:** a format slices each structure out at the size it needs, then reads inside. A read past the view's end is then a bug in our reading code, not in the input: it throws `std::out_of_range` rather than read memory the view does not own.
- **Reads inline:** every font table search passes through them, so they live in the header; the check stays on each read, only its throw (`throwOutside`) is out of line. As calls they cost shaping half its time (`docs/architecture/shaping.md`, "Speed").
- **The bytes must outlive the view.**
- Tests (`tests/byte_view_test.cpp`): byte order, signs, slices inside and out (wrapping numbers included), reads past the end throwing and reads ending exactly at it not, a slice's own bounds.

## The direct-mapped cache (`base/direct_mapped_cache.h`)

`DirectMappedCache<keyBits, valueBits, slotBits = 8>`, HarfBuzz's `hb_cache_t` (`hb-cache.hh`): small values by small keys, for lookups that cost a table search, as a glyph's classes.

- **One slot a key's low bits:** the slot keeps the key's high bits beside the value, so `get(key, value)` is one read and one compare; `set` overwrites, so of two keys sharing a slot the later is kept.
- **Never a wrong answer:** a key or value wider than its bits is not kept; an empty slot is all ones and a miss, as is the one key and value that fill a slot with all ones.
- **A bool and the value by reference,** as HarfBuzz's `get`, not a `std::optional`: GCC built the optional on the stack in two stores read back as one load, which the CPU cannot forward, so a hit cost 8.5 ns, not 0.7.
- **Size:** 2^slotBits slots of the smallest unsigned integer holding both: 512 bytes for 16-bit glyphs to 3-bit classes, 1 KB for 21-bit code points to 16-bit glyphs.
- **Tests** (`tests/direct_mapped_cache_test.cpp`): misses when empty or cleared, a shared slot both ways round, too-wide keys and values left out, a slot filled exactly, the sizes.

## Hashing (`base/hash.h`)

`Fnv1aHash`: FNV-1a, 64-bit, from GameEngine's core hash header; each byte mixed in by exclusive or, then multiplied by the FNV prime. For cache keys (the glyph cache), as it gives the same hash on every run, unlike an address; not for security, as collisions are easy to make on purpose. `add` hashes a number by its exact bits; structs go field by field, since padding bytes hold anything.

## The sRGB curve (`base/srgb.h`)

`srgbToLinear` and `linearToSrgb`, from GameEngine: a straight line near black, then a 2.4 power, the switch points 0.04045 and 0.0031308 as IEC 61966-2-1. In `float`, as Skia's mask gamma builds its tables with them (`text/mask_gamma.h`); every byte survives the round trip.
