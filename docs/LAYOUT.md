# Source layout (planned)

Folders under `src/`, lowest layer first. A folder includes only from folders in lower layers. Includes are written from the `src` root with the folder, never `../`.

| Layer | Folder | Holds |
|---|---|---|
| 0 | `base/` | Strings, UTF-8, geometry (points, rects, 2D transforms), damage, the pixel buffer, hashing, CRC-32, checked arithmetic |
| 1 | `core/` | Settings visitor, commands, job system, profiler |
| 1 | `encoding/` | The Encoding spec: labels, decoders and encoders, tables generated from its indexes |
| 1 | `unicode/` | Character data generated from the UCD, line breaking, bidi |
| 2 | `gc/` | The garbage-collected heap shared by JS and the DOM |
| 2 | `text/` | Font parsing, glyph rasterizer, glyph cache, shaping |
| 2 | `compression/` | Inflate, brotli, zlib streams (stored blocks for now), Adler-32 |
| 3 | `net/` | URL, TLS, HTTP, cookies, cache |
| 3 | `image/` | PNG, JPEG, GIF decoders and the PNG writer (above `compression/`, which PNG needs) |
| 3 | `adblock/` | Filter parsing, token index, matching |
| 3 | `js/` | The JavaScript engine |
| 4 | `dom/` | Nodes, the tree, events |
| 5 | `html/` | Encoding sniffing (the prescan), tokenizer, tree builder |
| 5 | `css/` | Parser, selectors, cascade, computed values |
| 6 | `layout/` | The layout tree and formatting contexts |
| 7 | `paint/` | Display lists, the CPU rasterizer, later the GPU rasterizer and compositor |
| 8 | `bindings/` | Generated WebIDL bindings |
| 8 | `page/` | A page: loading, the event loop, navigation |
| 9 | `plugins/` | Plugin loading, isolated worlds, `browser.*` |
| 9 | `platform/` | Window, SDL input, the command pipe, processes |
| 10 | `browser/` | Tabs, UI, history, settings |
| 11 | `app/` | `main`, launch options |

Created as phases need them; a test checks includes against this table once phase 0 is built.
