# Docs index

Every doc, one line each.

| Doc | What it is |
|---|---|
| `README.md` | Pitch, features, install, build |
| `ROADMAP.md` | Planned and done work by phase; work order |
| `docs/LAYOUT.md` | `src/` folders and their layers |
| `docs/BUILDLOG.md` | Why things were built, what was tried and measured: the index of its parts |
| `docs/buildlog/phase-00.md` | The build log: planning and phase 0 |
| `docs/buildlog/phase-01.md` | The build log: phase 1 |
| `docs/buildlog/phase-01-2.md` | The build log: phase 1, part 2 |
| `docs/buildlog/phase-02.md` | The build log: phase 2 |
| `docs/buildlog/phase-03.md` | The build log: phase 3 |
| `docs/architecture/testing.md` | The test framework, `tests.exe` and its options, the progress bar, the visible runner |
| `docs/architecture/base.md` | `src/base/`: UTF-8 encoding, ASCII, UTF-16, rects, damage, the pixel buffer, CRC-32, byte views, hashing, the sRGB curve |
| `docs/architecture/encoding.md` | `src/encoding/`: the spec's data fetched and generated, labels, the BOM sniff, decoders, UTF-8 to UTF-16, their tests |
| `docs/architecture/html.md` | `src/html/`: sniffing a page's encoding, the prescan, the fallback setting, the tokenizer, html5lib's tokenizer and encoding tests |
| `docs/architecture/tree-builder.md` | `src/html/`'s tree builder: parsing a page's bytes or text, the insertion modes, the stack of open elements, formatting elements, tables, templates, framesets, quirks, WPT's tree tests |
| `docs/architecture/dom.md` | `src/dom/`: nodes and their links, insert and remove, the per-document pools, known and interned names, the tree printed as the tests write it |
| `docs/architecture/css.md` | `src/css/`: computed style in shared groups, the system colours, HTML's default rules by tag name, resolving with inheritance and sharing, its tests |
| `docs/architecture/layout.md` | `src/layout/`: boxes, building the box tree (anonymous blocks, a block inside an inline, the root), printing it for --dump layout, its tests |
| `docs/architecture/paint.md` | `src/paint/`: the display list, recording it from fragments in Appendix E's order, finding runs by rows, the CPU raster of a damaged rect, their tests |
| `docs/architecture/compression.md` | `src/compression/`: zlib streams of stored blocks, Adler-32 |
| `docs/architecture/image.md` | `src/image/`: the PNG writer |
| `docs/architecture/unicode.md` | Character data from the UCD: the code point trie, generating C++, the tables, break machines, the line breaker (UAX 14), its speed, their tests |
| `docs/architecture/text.md` | `src/text/`: opening a font, the table directory, the small tables, characters to glyphs (cmap), glyph outlines and metrics, system fonts and mapped font files, their tests, the font dumps they compare against |
| `docs/architecture/kerning.md` | `src/text/`'s kerning: Coverage and ClassDef, GDEF and the glyphs lookups skip, GPOS's lists, pair lookups, the `kern` table, kerning a run, their tests |
| `docs/architecture/shaping.md` | `src/text/`'s shaper: a run of text to positioned glyphs, its tests against the HarfBuzz oracle |
| `docs/architecture/substitution.md` | `src/text/`'s GSUB substitutions: single, multiple and ligature lookups, their passes over a run, ligature ids and classes, the growth cap, their tests |
| `docs/architecture/contextual-substitution.md` | `src/text/`'s GSUB contextual and chained contextual substitutions: their subtables, matching a rule, nested lookups, the work budget, digests, their tests |
| `docs/architecture/rasterizer.md` | `src/text/`'s glyph rasterizer: subpixels, curves to lines, coverage, the glyph cache, gamma and contrast, drawing a glyph, their tests |
| `docs/architecture/paragraph.md` | `src/text/`'s paragraphs: line metrics by DirectWrite's rule and Blink's rounding, filling lines greedily from break opportunities, drawing glyph runs and filled lines, their tests |
| `docs/architecture/window.md` | The SDL3 window: starting without idle wake-ups, waiting, waking, showing changed pixels, repainting while resized, input, screenshots, the picture, the main loop |
| `docs/architecture/build.md` | CMake, the presets, compiler flags, `src/app/`, the code style file |
| `docs/architecture/settings-and-commands.md` | `src/core/`, the command pipe, `src/app/`: settings, `settings.cfg`, commands, the pipe, launch options, `--headless --dump dom` |
| `docs/architecture/clock.md` | `src/core/clock`: the monotonic and wall clocks, real and fake, and the check that keeps the OS's out |
| `docs/architecture/docs-check.md` | `tools/docs_check.py`: what each check fails on, the report, its tests |
| `docs/architecture/format-check.md` | `tools/format_check.py`: which C++ files must match `.clang-format`, how it runs, its tests |
| `docs/architecture/literal-check.md` | `tools/literal_check.py`: no character beyond ASCII in a C++ literal, how it reads C++, where it runs |
| `docs/architecture/personal-check.md` | `tools/githooks/`: git hooks that refuse personal details in a commit, what counts, its tests |
| `docs/architecture/hooks.md` | `tools/hooks/`: the checks Claude Code runs around Claude's tool calls, how each answers, their tests |
| `docs/research/BROWSER_UI.md` | Browser UI by evidence: pointing laws, tab and navigation studies, shortcuts, the address bar, readability, WCAG 2.2, open questions |
| `docs/research/PARAGRAPH.md` | A first paragraph: line height and baseline from the font as browsers on Windows get them (measured), filling lines, glyphs at fractional sizes; what Ocelot takes |
| `docs/research/FIRST_LAYOUT.md` | The page on screen before CSS: the default style sheet in five engines, computed style storage, Windows default fonts, boxes, blocks and margin collapsing, lines, dirty layout, painting order, display lists, scrolling, dumps; the plan |
| `docs/research/BLOCK_IN_INLINE.md` | A block inside an inline: the spec's split and empty lines, how Chromium and Servo collapse its margins with the blocks around it, WPT's tests; the plan |
| `docs/research/TAB_STOPS.md` | Tab stops: CSS Text 3's tab-size and tab stop, how Chromium, Firefox and Ladybird measure and paint tabs, view source's tab size; the plan |
| `docs/research/VIEW_SOURCE.md` | View source: how Chromium, Firefox and Ladybird generate it as a document, tokens, colours, line numbers, dark mode; WebKit and Servo; the plan |
| `docs/research/SHAPING.md` | Latin shaping: what CSS and HarfBuzz require, what Windows' fonts ask (measured), how browsers cache shaped text, options |
| `docs/research/CONTEXTUAL_SUBSTITUTION.md` | GSUB types 5 and 6: the spec, how HarfBuzz runs nested lookups and its work budget, Windows' fonts measured, options |
| `docs/research/LINE_BREAKING.md` | UAX #14 for Unicode 18, its test, how breakers run its rules (Unicode's state machine), what CSS adds, options |
| `docs/research/BROWSER_PLAN.md` | How browsers are built, the ad blocker, plugins, what is not by hand, portability, testing, the phase plan |
| `docs/research/ANTI_ADBLOCK.md` | How sites fight ad blockers (YouTube's fake buffering, lockers, server-side ads), uBO's scriptlets, Brave; what a built-in blocker can do; the options |
| `docs/research/FROM_GAMEENGINE.md` | What the workflow keeps from GameEngine, how it changes here, and why |
| `docs/research/LIGHTWEIGHT.md` | How browsers keep RAM and CPU low (processes, background tabs, timers, gaming modes, EcoQoS) and what Ocelot takes |
| `docs/research/CLOCK_HEADLESS.md` | Clocks tests can fake, headless runs and hidden copies in shipped browsers; what Ocelot takes |
| `docs/research/SETTINGS_COMMANDS.md` | How browsers store settings and are driven from outside; why a named pipe, not a port |
| `docs/research/COLOR_SCHEME.md` | Dark and light: the specs' colour schemes, the canvas colours Chromium, Firefox and WebKit use; what Ocelot takes |
| `docs/research/ENCODING.md` | Encodings: the Encoding and HTML specs' sniffing and prescan, usage, how five engines decode and sniff, tests; the options |
| `docs/research/LATE_META.md` | A `<meta charset>` past the first 1024 bytes: the spec's change the encoding, whatwg/html#6962, how far four engines look, WPT's and html5lib's tests; the options |
| `docs/research/HEADLESS_DOM.md` | `--headless --dump dom`: what five engines print as a DOM, loading a document from bytes, a local file's encoding when undeclared, writing the output; the options |
| `docs/research/HTML_TOKENIZER.md` | The HTML tokenizer: the spec's 84 states, character references and their storage, html5lib's tests, how five engines tokenize and what made them fast; the options |
| `docs/research/TREE_BUILDER.md` | The HTML tree builder and DOM nodes: the spec's 21 insertion modes, WPT's 1973 tree tests, how six parsers build theirs and five engines store nodes; the options |
| `docs/research/SCROLLING.md` | Scrolling the viewport: CSSOM View's scrolling area and clamping, each key's and the wheel's step in four engines, CPU blitting before compositors, HCI studies on wheels, paging and animation; the plan |
| `docs/research/REFTESTS.md` | `--dump png` and reference pages: WPT's reftests and fuzzy meta to the letter, Ladybird's, Chromium's, Firefox's and Servo's, command-line screenshots; the plan |
| `docs/research/CSS_SYNTAX.md` | CSS syntax: Syntax 3's tokens and parser with nesting, css-parsing-tests and WPT, HTML's style sheet counted, how four engines tokenize and parse and what made them fast; the plan |
| `docs/research/SELECTEDCONTENT.md` | `selectedcontent`: the spec's copy of the selected option, how four engines do it, its cost while parsing, what our DOM lacks |
| `docs/research/FOREIGN_CONTENT.md` | Foreign content: SVG and MathML in HTML, the dispatcher and the foreign rules, Blink's name tables, the WPT runs waiting, the plan |
| `docs/research/FRAGMENTS.md` | Fragment parsing (`innerHTML`'s parser): the spec's redirection map, five engines' roots, contexts and fast paths; the depth limit of 512 in five engines and the open spec issue; the plan |
| `docs/research/UNICODE.md` | Unicode data: the UCD (18.0), what each feature needs, where engines get theirs, tries and their sizes; what Ocelot takes |
| `docs/research/FONTS.md` | Reading TrueType and OpenType: how engines do it, the tables, the fonts on Windows measured, parser bugs and limits, finding system fonts, test fonts; what Ocelot takes |
| `docs/research/KERNING.md` | Kerning: GPOS pair lookups and the kern table, how HarfBuzz picks, Windows' kerning measured; what Ocelot takes |
| `docs/research/RASTERIZER.md` | Glyph rasterizers and caches: how engines fill outlines, overlaps, flattening, hinting, gamma, cache budgets, GameEngine's parts; the options |
| `docs/research/WINDOW.md` | Waiting with no CPU, presenting CPU pixels, high DPI and input with SDL3, how SDL3 is built; what Ocelot takes |
| `.claude/skills/compact-docs/SKILL.md` | Shrinking a doc under its budget without losing a fact |
| `.claude/skills/drive-browser/SKILL.md` | Driving the user's copy or a hidden copy of Claude's own, and closing it in the same step |
| `.claude/skills/docs-review/SKILL.md` | The docs review at the end of a phase |
