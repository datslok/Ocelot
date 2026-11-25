# A browser from scratch: research and plan

How real browsers are built, what that means here, and the build order. Written Nov 25, 2026, before any code.

The goal is **fast and capable**, with a **built-in ad blocker** and **plugins** that are easy to write. Everything is written by hand, the JavaScript engine included, with a few named exceptions where hand-writing would be unsafe or would not teach anything.

Tags: **[read]** is stated in a source, **[inf]** is our inference.

## Sources

- WHATWG specs: HTML (tokenizer, tree builder, event loop, navigation), DOM, URL, Fetch, Encoding (html.spec.whatwg.org, dom.spec.whatwg.org, url.spec.whatwg.org, fetch.spec.whatwg.org, encoding.spec.whatwg.org).
- W3C CSS specs: Syntax 3, Cascade 5, Selectors 4, CSS 2.2 visual formatting model, Flexbox 1, Grid 2, Fonts 4, Text 3 (drafts.csswg.org).
- ECMA-262 (tc39.es/ecma262) and its conformance suite test262 (github.com/tc39/test262).
- Conformance suites: html5lib-tests (tokenizer and tree construction), Web Platform Tests (wpt.fyi), Acid1/2/3.
- Ladybird: the one browser being built from scratch today, including its own JS engine (LibJS) and web engine (LibWeb). Newsletters at ladybird.org/news, source at github.com/LadybirdBrowser/ladybird.
- Brave's ad blocker, adblock-rust (github.com/brave/adblock-rust, brave.com/blog/improved-ad-blocker-performance), uBlock Origin's filter syntax docs (github.com/gorhill/uBlock/wiki/Static-filter-syntax), Adblock Plus filter docs (help.adblockplus.org).
- Chrome and Firefox WebExtensions docs (developer.chrome.com/docs/extensions, developer.mozilla.org/docs/Mozilla/Add-ons/WebExtensions).
- Chromium's design docs: multi-process architecture, site isolation, the compositor (chromium.org/developers/design-documents).
- V8's blog (v8.dev/blog): hidden classes, inline caches, Ignition (register bytecode), Sparkplug (baseline JIT), Orinoco (GC).

## How far from scratch gets (Ladybird's numbers)

- Ladybird started in 2018 as SerenityOS's browser, has been a full-time team since 2024, and still targets its first **alpha in 2026** [read].
- WPT: passed **90% of subtests in Oct 2025** for the first time, about 2.07 million subtests passing in 2026, and past Safari Technology Preview by Oct 2026 [read, secondary reports].
- test262: **97.8%** of its imported subset (52,045 of 53,207) in Apr 2026 [read, secondary report].
- LibJS: AST, then a **register-based bytecode** (it moved off an accumulator design), inline caches stored in instructions, a hand-written assembly fast path for JS-to-JS calls [read].
- **What it means here [inf]:** simple sites (documents, Wikipedia, blogs, Hacker News) are reachable in months. Heavy apps (YouTube, Google Docs, Discord) take years. The roadmap is ordered so the browser is **usable on simple sites, with the ad blocker, early**, and grows outward from there.

## The pipeline every browser has

```
bytes -> decode (Encoding) -> HTML tokenizer -> tree builder -> DOM
                                                                |
CSS bytes -> CSS tokenizer -> parser -> rules -> cascade -------+-> computed style
                                                                      |
                                       layout tree -> layout (block, inline, flex, grid, table)
                                                                      |
                                       paint -> display list -> raster (CPU, then GPU) -> compositor -> screen
JavaScript: source -> lexer -> parser -> AST -> bytecode -> interpreter (-> JIT), reading and changing the DOM through bindings
```

### HTML
- The spec gives the tokenizer as a state machine (about 80 states) and the tree builder as insertion modes, including the error recovery every page relies on (misnested tags, the adoption agency algorithm). Following it to the letter is what makes the web work [read].
- **Here:** written straight from the spec, its step numbers in comments; tested against html5lib-tests from the first commit.

### CSS and style
- Parser per Syntax 3 (tokens, then rules and declarations, never failing on bad input).
- Selector matching right to left, with a **Bloom filter of ancestors** to reject descendant selectors cheaply, rules **bucketed by their rightmost id, class or tag** so each element only tests rules that might match, and **style sharing** between siblings with the same classes (WebKit, Blink, Servo) [read].
- **Cost grows with:** the elements whose style is dirty, not the page size. Invalidation sets (what a class or attribute change can affect) decide what is dirty.

### Layout
- CSS 2.2 block and inline formatting contexts first (line breaking, floats), then positioning, tables, flexbox, grid.
- A layout tree separate from the DOM (a `display: none` subtree has no boxes, one element can make several boxes).
- **Cost grows with:** the dirty subtrees. Each box keeps a "needs layout" bit and its last result, so a change re-lays out only up to the nearest box whose size does not depend on its contents.

### Text
- The hardest part of painting a page. Font files (TrueType/OpenType: `glyf` quadratic outlines, `CFF` cubic), a glyph rasterizer with anti-aliasing, a glyph cache, shaping (kerning, ligatures, and in Arabic or Indic scripts, shaping is required to be readable), bidi (Unicode UAX 9), line breaking (UAX 14).
- **Here:** our own font parser, rasterizer, glyph cache and simple Latin shaping (kerning through `kern`/`GPOS` pairs). Full shaping of complex scripts is a big subject; see the exceptions below.

### Painting and compositing
- Paint produces a **display list** (rectangles, borders, glyph runs, images, clips), not pixels. A rasterizer turns it into tiles. A compositor stacks the layers and scrolls them without repainting (Chromium's cc, WebRender in Firefox) [read].
- **Here:** a CPU rasterizer first (simple, and it stays as the reference in tests, like GameEngine's software renderer), then Vulkan: the display list drawn by the GPU, tiles cached, scrolling and animated transforms done by the compositor at the screen's rate.
- **Cost grows with:** the damaged area and what moves, not the page size.

### JavaScript
- The V8 lineage: tagged values (**NaN-boxing**, every value 64 bits), **hidden classes/shapes** so objects with the same layout share one description, **inline caches** so a property read at one spot remembers where it found the property last time, a **register bytecode** interpreter (V8's Ignition, LibJS), then a **baseline JIT** that turns bytecode into machine code with no optimisation (V8's Sparkplug), then an optimising JIT (V8's TurboFan/Maglev) [read].
- GC: precise mark and sweep first, then generational and incremental so pauses stay below a frame [read, V8 Orinoco].
- **One heap for JS and the DOM** (Ladybird's LibGC, Blink's Oilpan): DOM nodes are GC objects, so no reference cycles leak between JS and the page [read].
- Regex engine of its own (backtracking first; ECMAScript regex semantics are backtracking by spec).
- **Here:** interpreter with shapes and inline caches from the start (they decide the design; adding them later means rewriting), the JIT much later, after measuring. Each step is checked against test262.

### Networking
- WHATWG URL parser (its own spec, many traps), HTTP/1.1, then HTTP/2 (binary framing, HPACK), HTTP/3 much later (QUIC). Cookies (RFC 6265bis), an HTTP cache, gzip/deflate, brotli (`Content-Encoding: br` is most of today's web).
- **Here:** all by hand except TLS (below). Inflate and brotli by hand are good, testable learning.

### Processes and safety
- Chrome, Firefox and Safari put each site's pages in their own sandboxed renderer process; the browser process holds the network, cookies and UI. A bug in the HTML, CSS or JS engine then cannot read other sites or the disk [read, Chromium site isolation].
- **This matters more for a hand-written engine:** a new JS engine will have memory bugs, and every page it runs is untrusted code from the internet [inf].
- **Here:** one process at first, but the engine reaches the network, storage and screen only through **interfaces shaped like messages** (no shared pointers across them). Splitting into processes later is then moving those interfaces onto IPC, not a rewrite. Then a sandbox per OS (Portability below).

## The ad blocker

### Filter lists
- EasyList (ads) and EasyPrivacy (trackers), plus uBlock Origin's own lists, in the Adblock Plus / uBO syntax:
  - **Network filters**: `||ads.example.com^`, `/banner/*$image,third-party`, exceptions `@@||example.com/ads.js$script`, options for resource type, first or third party, domains.
  - **Cosmetic filters**: `example.com##.ad-banner` hides elements; generic ones (`##.ad`) apply on every site.
  - Later: procedural cosmetics (`:has-text()`, `:upward()`), scriptlets (small scripts that neuter anti-adblock code), redirects to harmless stand-ins (`$redirect=noop.js`).
- Tens of thousands of filters together [inf: about 100,000 across EasyList, EasyPrivacy and uBO's lists; to measure].

### Matching fast (adblock-rust's design)
- Every alphanumeric run in a filter must also appear in any URL it matches. So each filter is filed under one of its runs (**a token**), hashed to an integer; a URL is split into its tokens, and only the filters under those tokens are tested [read].
- Filters are filed under their **rarest** token so buckets stay small; filters with no usable token go in one small fallback list [read].
- Brave measured **5.7 µs per request** on average for EasyList plus EasyPrivacy with this design (an early version; later work cut memory by 75% and matching by another 13%) [read].
- The compiled engine is **saved to disk**, so a start loads it in milliseconds instead of parsing lists [read].
- **Cost grows with:** the tokens in the URL and the size of their buckets, not the number of filters.

### What owning the engine gives
- **Blocking before the request leaves** in the network layer: a page cannot get around it, and nothing blocked is downloaded.
- **Cosmetic filters inside the style engine**, as a style sheet of their own with its own origin, matched with the same Bloom filters and buckets: hidden before the first paint, no flash of the ad, no JS needed [inf].
- Extensions in other browsers reach the network through an API made for them (Chrome's Manifest V3 limits rules and dynamic blocking). Built in, none of that applies.

## Plugins

**In plain terms:** a plugin is a small add-on written in JavaScript. It is a folder with:

- `plugin.json`: its name, version, and the permissions it asks for ("read and change pages on example.com", "see the tabs", "store settings");
- a **background script** that runs on its own while the browser is open (reacts to new tabs, keeps state, adds menu items);
- **content scripts** that run inside matching pages and can read and change them (a dark mode, a word counter, a reader view);
- optionally **pages** in HTML (a settings page, a popup from a toolbar button).

They talk to the browser through one object, `browser.*`: `browser.tabs`, `browser.storage`, `browser.menus`, `browser.network` (watch or block requests), `browser.ui` (toolbar buttons, side panels).

- This is the shape of Chrome's and Firefox's WebExtensions [read], kept so that porting a real extension later is realistic. The API itself is ours and much smaller to start.
- Content scripts run in an **isolated world** (Chrome's term): they see the same DOM as the page but their own JS globals, so pages cannot tamper with them, and they cannot be fooled by the page's variables [read].
- **Permissions** are declared in `plugin.json`, shown on install, and checked by the browser on every API call.
- Easy to build: `ocelot.exe --load-plugin <folder>` loads one unpacked, it **reloads on save**, its errors show in a console, and a `plugins/examples/` folder holds working examples to copy.
- **The browser's own UI is HTML and CSS drawn by our engine** (Firefox does this) once the engine can, so a plugin adds a button or a panel by writing HTML, and the engine is tested by its own UI every day [inf]. Until then the UI is drawn directly (see phase 3).
- Plugins depend on the JS engine and DOM bindings, so they come after those. The ad blocker does not depend on plugins: it is built in for speed.

## What is not written by hand, and why

| Piece | Why not by hand | Instead |
|---|---|---|
| **TLS and its cryptography** | Hand-written crypto leaks keys through timing and is wrong in ways tests do not find; every HTTPS page would be unsafe | One portable library on every OS behind our own `net/` TLS interface, as Chromium does with BoringSSL; certificates checked against the OS's trust store (Windows certificate store, Linux `/etc/ssl/certs`). Which library: see Portability |
| Complex-script shaping (Arabic, Indic, Thai) | Years of language-specific rules; nothing new to learn after Latin shaping | **HarfBuzz**, once our own Latin shaping works |
| Video and audio codecs (H.264, AV1, Opus) | Huge, patent-laden, hand-tuned SIMD | dav1d, libopus and friends, in the media phase |
| WebP, AVIF images | As above | libwebp, dav1d; PNG, JPEG and GIF are by hand |
| Unicode data (properties, line breaking, bidi classes) | Data, not code | Generated from the Unicode Character Database by a tool in `tools/` |
| Window and input | Not the point | SDL3, as in GameEngine |

## Portability (Windows first, Linux later)

Built and used on Windows; nothing may close the door on Linux. macOS is not a target (no Mac to test on).

| Concern | Windows | Linux | Plan |
|---|---|---|---|
| Window, input | SDL3 | SDL3 | Already portable |
| Compiler | GCC (MSYS2) | GCC | Plain C++23, no compiler-only extensions; CMake + Ninja on both |
| CPU | x86-64 | x86-64 | The JIT has one back end (x86-64); nothing else assumes x86, so ARM64 Linux stays possible |
| JIT memory | `VirtualAlloc`, `VirtualProtect` | `mmap`, `mprotect` | Behind one `platform/` executable-memory interface, never writable and executable at once |
| GPU | Vulkan | Vulkan | Vulkan on both; the CPU rasterizer is the fallback |
| Fonts | Files in `C:\Windows\Fonts`, list from DirectWrite or the registry | fontconfig | Our own parser and rasterizer on both; only **finding** fonts is per OS |
| TLS | | | One library on both (below); trust store per OS |
| Sandbox | Restricted tokens, AppContainer | seccomp-bpf, namespaces | Per OS in `platform/`, behind one interface (Chromium does the same) [read] |
| Processes, IPC | Named pipes | Unix sockets | Behind one channel interface |

- **Rule:** OS headers only in `platform/`. A test checks it, as GameEngine checks layers.
- **Windows only until the Linux phase** (the user's choice; it can move earlier). What keeps the port small: OS code only in `platform/` (checked), GCC on both so no compiler differences, LF endings, no Windows types in interfaces. The port is then `platform/` alone plus Linux CI and Ubuntu under WSL2 for local runs (the window too, through WSLg) [inf].

### The TLS library

| Library | For | Against |
|---|---|---|
| **BoringSSL** | Chromium's and Android's; the best-tested TLS client against the real web; HTTP/2 and QUIC needs covered | Built with CMake; no stable API (Google pins a commit); larger |
| mbedTLS | Small, plain C, Apache 2.0, TLS 1.3 | Fewer real-world browser users; slower crypto on some paths |
| OpenSSL | Everywhere | Large and complex to vendor |

**Recommendation [inf]:** BoringSSL, built once by a script into `external/`, pinned to a commit. It is what a browser's TLS should match, and HTTP/3 later needs its QUIC hooks.

## Testing

| Suite | Checks | When |
|---|---|---|
| Unit tests (our own framework in `tests/`: both values printed, a failed check lets the test go on) | Every system | Every commit |
| html5lib-tests | Tokenizer and tree builder | From phase 2 |
| test262 | The JS engine | From phase 6; pass rate tracked per commit |
| WPT (a chosen subset, growing) | DOM, CSS, layout, fetch | From phase 7 |
| Reference pages (render a local page with the CPU rasterizer, compare with a saved image and a layout-tree dump) | Layout and paint | From phase 3, in CI |
| Acid1, Acid2, Acid3 | Milestones | Phases 3, 4, 8 |
| Filter-list tests (URLs that must and must not be blocked) and a requests-per-second benchmark | The ad blocker | Phase 5 |
| Speedometer 3, JetStream, MotionMark | Speed | Once they run |

Commands to a running browser on a local socket (`ocelot.exe --send open https://...`, `screenshot`, `dump-layout`, `quit`), as in GameEngine, so tests and an agent can drive it.

What the browser keeps from GameEngine's workflow, and how it changes: `docs/research/FROM_GAMEENGINE.md`.

## Plan (the roadmap's phases)

Each ends in something you can run and see. The order is chosen so the browser is useful on simple sites with the ad blocker before the JS engine exists.

| Phase | Builds | Milestone |
|---|---|---|
| 0 | Repo, CMake + Ninja, tests, settings and commands, command socket, SDL3 window, CPU pixel buffer | A window, driven from the command line |
| 1 | Text: TrueType parser, glyph rasterizer, glyph cache, Latin shaping (kerning), UTF-8 | A paragraph in a system font, crisp at any size |
| 2 | HTML: Encoding, tokenizer, tree builder, DOM | Every html5lib tree-construction test passing; a DOM dump of a saved page |
| 3 | CSS and the first layout: parser, selectors, cascade, block and inline layout, paint to a display list, CPU raster; a simple browser UI | A saved page, styled, scrollable; Acid1 |
| 4 | Network and navigation: URL, TLS (library), HTTP/1.1, inflate, brotli, cookies, cache; links, history, tabs; PNG, JPEG, GIF; floats, positioning, tables | Browsing Wikipedia and Hacker News without JS; Acid2 |
| 5 | Ad blocker: list parser, token index, network blocking, cosmetic hiding, saved engine, list updates | EasyList and EasyPrivacy blocking on real sites, µs per request measured |
| 6 | JavaScript engine: lexer, parser, register bytecode, interpreter, shapes, inline caches, GC, built-ins, regex | A REPL; test262 pass rate tracked |
| 7 | JS meets the page: bindings generated from WebIDL, one heap with the DOM, events, the event loop, timers, `fetch` | Interactive sites (menus, forms, simple apps) |
| 8 | Plugins: `plugin.json`, background and content scripts, isolated worlds, permissions, `browser.*`, reload on save | Example plugins working; Acid3 |
| 9 | GPU painting and compositing: Vulkan display-list raster, layers, tiles, compositor scrolling | Smooth scrolling at the screen's rate on long pages |
| 10 | Processes and sandbox: renderer processes, capped and measured for RAM (`docs/research/LIGHTWEIGHT.md`), IPC, restricted tokens | A crashing page does not take down the browser |
| 11 | Modern CSS: flexbox, grid, custom properties, media queries, transitions and animations, transforms, web fonts (WOFF2), bidi, HarfBuzz | Modern layouts render as in Chrome |
| 12 | JS speed: baseline JIT, generational and incremental GC | JetStream and Speedometer measured against before |
| 13 | HTTP/2, the browser UI in HTML, ad blocker v2 (procedural cosmetics, scriptlets, redirects) | uBO-level blocking |
| 14 | Canvas 2D, media (video, audio), WebGL | YouTube plays |
| 15 | Linux: `platform/` for Linux, Linux CI, the seccomp sandbox (movable earlier) | Builds, passes its tests and browses on Linux |

What the cost of each grows with is stated in its own plan when the phase starts, as in GameEngine.

## Decided

- Windows first, Linux supported later, so portable from the start (Portability above). No macOS.
- The GitHub repo is private.

## Open questions (for the user)

- TLS library: BoringSSL (recommended) or mbedTLS.
