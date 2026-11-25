# Image

Covers: `src/image/`

Layer 3 (`docs/LAYOUT.md`), above `compression/`: the PNG writer for now; the PNG, JPEG and GIF decoders come with phase 4.

## The PNG writer (`image/png_writer.h`)

`encodePng(buffer)` gives a `base::PixelBuffer` as a PNG file's bytes ([PNG 3rd edition](https://www.w3.org/TR/png-3/)):

| Part | Holds |
|---|---|
| Signature | `89 50 4E 47 0D 0A 1A 0A` |
| `IHDR` | Width and height (big-endian), bit depth 8, colour type 2 (RGB), compression 0, filter 0, no interlacing |
| `IDAT` | Every row, top down, led by filter type 0 (none), then red, green and blue per pixel; one zlib stream of stored blocks (`docs/architecture/compression.md`) |
| `IEND` | Empty |

Each chunk carries its length and a CRC-32 of its type and data (`base/crc32.h`). The buffer's unused top byte is left out, so the image has no transparency.

- **Not compressed:** stored blocks are exact and quick to write; a 1024 by 768 picture is about 2.4 MB. Real deflate compression (phase 4) replaces `zlibStored` here and nothing else.
- **An empty buffer is refused** (`std::invalid_argument`): PNG has no image without pixels (§11.2.1).
- **Cost:** the rows once into a raw copy and once into the stream: about 2.3 MB each at 1024 by 768, freed when the call ends.

## Tests

`tests/png_writer_test.cpp`: two pixels byte for byte against a file made by Python's `zlib` and `struct`; rows, filter bytes and size; empty buffers refused. A 300 by 200 gradient (three stored blocks) was checked once by Python: every CRC, the stream unpacked, all 60000 pixels.
