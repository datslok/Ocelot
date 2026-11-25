# Compression

Covers: `src/compression/`

Layer 2 (`docs/LAYOUT.md`): zlib streams for now; inflate and brotli by hand come with phase 4, and real deflate compression with them.

## zlib (`compression/zlib.h`)

| Name | Does |
|---|---|
| `adler32(bytes)` | RFC 1950's checksum: two sums modulo 65521, reduced once every 5552 bytes (zlib's `NMAX`, the most before they could overflow 32 bits) rather than once a byte |
| `zlibStored(bytes)` | The bytes as a zlib stream of stored deflate blocks: the header `78 01`, blocks of at most 65535 bytes (`BFINAL` on the last; `LEN` and its complement `NLEN`, little-endian), the Adler-32 big-endian. An empty input is one empty final block |

**Not compressed:** stored blocks are valid for any reader and exact, so the PNG writer can use them before a compressor exists (`docs/research/CLOCK_HEADLESS.md`, "Screenshots"). Cost: the input once more plus 5 bytes per 64 KB.

## Tests

`tests/checksum_test.cpp`: Adler-32 of the empty input, "Wikipedia" and a 100000-byte run (the value checked with Python's zlib); stored streams empty, small and split into two blocks, each byte checked. Python's `zlib.decompress` opened the expected streams.
