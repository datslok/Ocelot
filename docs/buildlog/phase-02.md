# Build log: phase 2

## Phase 2: HTML

### `encoding` (Nov 28, 2026)

- Researched first (`docs/research/ENCODING.md`): the Encoding and HTML specs read live, Firefox's encoding_rs and chardetng, Chromium, WebKit, Ladybird and Servo read in their source, W3Techs and Chrome's use counters, the tests. UTF-8 is 99.1% of sites; Ladybird replaced its decoders with encoding_rs, Chromium and WebKit replaced ICU for CJK with their own; no engine reloads on a late meta as the spec says. The user's picks: our own decoders (rule 13 leaves text encodings to us), UTF-16 output, every decoder but CJK now (CJK and encoders in phase 4), windows-1252 as the fallback, a late meta switched on the fly or ignored until navigation exists.
- Substep 1: `encoding/` at layer 1, the spec's `encodings.json` and `indexes.json` pinned to a commit of its repository (GitHub publishes no checksum; the first download's `indexes.json` matched the spec site's). Each file first landed in a folder of its own name, which Windows refused: folders are named by stem. 40 encodings and 228 labels generated; `getEncoding` copies at most 19 bytes whatever a page sends. The UTF-8 decoder moved from `base/` to `encoding/` and writes UTF-16; nothing in `src/` used the code point decoder. `base/ascii.h` gathers the settings key's private ASCII helpers for labels and the HTML parser to come; the encoder's own surrogate check went for `base/utf16.h`'s. The ASCII fast path waits for a measurement, as before. 13 plants in the C++ and 3 in the generator, all caught.
