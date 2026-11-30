# The HTML tree builder and DOM nodes

Research for the roadmap's tree builder step: what the spec's tree construction requires now, the tree-construction tests, how six parsers build theirs, how five engines store DOM nodes, and the options for Ocelot. Read Nov 30, 2026. **[read]** = seen in the spec, a source file or the tests; **[inf]** = inferred.

Sources: the spec, [P](https://html.spec.whatwg.org/multipage/parsing.html) ("Last Updated 27 November 2026"), downloaded and counted; [DOM](https://dom.spec.whatwg.org/); the tests, [WPT parsing resources](https://github.com/web-platform-tests/wpt/tree/master/html/syntax/parsing/resources), all 62 files downloaded and counted; the engines' source at `main`: [Blink](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/html/parser/), [WebKit](https://github.com/WebKit/WebKit/tree/main/Source/WebCore/html/parser), [Firefox](https://github.com/mozilla-firefox/firefox/tree/main/parser/html), [Ladybird](https://github.com/LadybirdBrowser/ladybird/tree/master/Libraries/LibWeb/HTML/Parser), [html5ever](https://github.com/servo/html5ever/tree/main/html5ever/src/tree_builder), [lexbor](https://github.com/lexbor/lexbor/tree/master/source/lexbor/html/tree).

## What the spec requires

- **21 insertion modes** (P#tree-construction, §13.2.6.4.1 to .21) **[read]**: initial, before html, before head, in head, in head noscript, after head, in body, text, in table, in table text, in caption, in column group, in table body, in row, in cell, in template, after body, in frameset, after frameset, after after body, after after frameset. "In select" and "in select in table" are gone with customizable `<select>` ([whatwg/html#10548](https://github.com/whatwg/html/pull/10548), Jul 2025): `select`, `option`, `optgroup`, `hr`, `input` are handled in "in body". Foreign content (§13.2.6.5) is rules, not a mode.
- **Parser state** (§13.2.4) **[read]**: the stack of open elements; the list of active formatting elements with markers (pushed for applet, object, marquee, template, td, th, caption) and the Noah's Ark clause (at most 3 entries with the same name, namespace and attributes after the last marker); the stack of template insertion modes; head and form element pointers (the form pointer ignored inside templates); frameset-ok; "parser scripting disabled"; the original insertion mode; foster parenting (§13.2.6.1) when the target is table, tbody, tfoot, thead or tr.
- **Categories** **[read]**: 81 special HTML elements plus MathML mi, mo, mn, ms, mtext, annotation-xml and SVG foreignObject, desc, title; 14 formatting elements (a b big code em font i nobr s small strike strong tt u).
- **Scopes** **[read]**: default (19 element types, `select` now among them), list item (+ ol, ul), button (+ button), table (html, table, template). Select scope is gone.
- **Adoption agency** (in "in body") **[read]**: the outer loop stops at 8 rounds; past the inner loop's third round a node is dropped from the formatting list (the inner loop itself has no bound; it walks the stack, so the stack's depth bounds it). Its outer body has 40 steps now, many about the sanitizer.
- **Foreign content** **[read]**: 44 breakout start tags, plus `<font>` with color, face or size, and `</br>`, `</p>`. Tables: SVG tag name fixes 37 entries, SVG attribute fixes 58, MathML 1 (definitionURL), foreign attribute namespaces 11 (xlink, xml, xmlns). MathML text integration points mi, mo, mn, ms, mtext; HTML integration points annotation-xml with encoding text/html or application/xhtml+xml, and SVG foreignObject, desc, title. The tree builder's dispatcher has 8 conditions for using HTML rules; its answer is also the tokenizer's CDATA flag.
- **Quirks from the DOCTYPE** ("initial") **[read]**: 63 quirks conditions (force-quirks, name not "html", 3 exact public ids, 1 exact system id, 55 public id prefixes, 2 prefixes only without a system id), 4 limited-quirks conditions. Not for `srcdoc` documents.
- **Processing instructions** are in HTML ([#12118](https://github.com/whatwg/html/pull/12118), Jun 2026): most modes "insert a processing instruction" **[read]**.
- **New machinery a first version can skip** **[inf]**: a sanitizer run during parsing (#12756), streaming insertion (#12758), the insertion target redirection map, pending text flushed before each non-character token (#13199, Nov 16, 2026). With no sanitizer config and an empty map, these steps do nothing **[read]**: the steps name them as optional inputs.
- **Scripting** **[read]**: only `</script>` ("prepare the script", the pause), `document.write` and SVG's `</script>` need a script engine. "Already started" is set when the script's document is the parser's own, as in fragments. The scripting flag changes only `<noscript>`: raw text when enabled, "in head noscript" when disabled.
- **Fragment parsing** (P#parsing-html-fragments) **[read]**: a new Document with the context's quirks mode, the tokenizer state from the context element (title, textarea RCDATA; style, xmp, iframe, noembed, noframes RAWTEXT; script script data; noscript RAWTEXT only with scripting; plaintext PLAINTEXT), a lone `html` root, "in template" pushed for a template context, a fake start tag token for the context (integration points), the form pointer from the nearest form ancestor; the children land in a DocumentFragment.
- **Limits and errors** **[read]**: "no limit on the depth of the DOM tree generated", while "practical concerns will likely force user agents to impose nesting depth constraints". Tree-construction errors have no codes: 46 bare "parse error"s.

## The tests

The tree-construction tests left html5lib-tests on Jun 26, 2026: its README says they are "now solely maintained on web-platform-tests", and its `tree-construction/` folder is gone **[read]**. Its tokenizer tests stay; Ocelot's pinned commit (Nov 5, 2026) is the latest **[read]**.

- **Format** (resources/README.md) **[read]**: `#data`, `#errors`, `#new-errors`, `#document-fragment` (a plain name is HTML, `svg x` and `math x` foreign), `#script-off` or `#script-on` ("otherwise, the test should be run in both modes"), `#document`. Tree lines start `| ` plus two spaces per depth; elements `<tag>` or `<svg tag>`, `<math tag>`; attributes on their own lines below, sorted by code unit, `xlink `/`xml `/`xmlns ` prefixes; text `"text"` with newlines raw; `<!-- data -->`; `<!DOCTYPE name "pub" "sys">`; `<?target data?>`; `content` for a template's contents. Only the count of error lines matters.

| Measure | Count | | Measure | Count |
|---|---|---|---|---|
| Files | 62 | | Using `<table` | 236 |
| Tests | 1973 | | `<script` | 222 |
| Fragment tests | 206 (67 foreign contexts) | | `<svg` / `<math` | 153 / 101 |
| `#script-on` / `#script-off` | 14 / 28 | | `<template` | 126 |
| Neither (run in both) | 1931 | | `<frameset` / `<select` | 117 / 85 |
| With `#new-errors` | 301 | | A PI in the tree | 85 |

- **Need JS: 6** (scripted_adoption01, scripted_ark, scripted_foster01 2, scripted_webkit01 2: DOM changes and `document.write`). The 8 other `#script-on` tests only need the flag **[read]**. So **1967 of 1973 can pass without JS**, the 1931 in both modes **[inf]**.
- **WPT's wrappers** feed each test by Blob URL, `document.write` and one character at a time, fragments through `innerHTML`, need a browser with JS, ignore errors and skip `#script-off` **[read]**: a native runner fits Ocelot now **[inf]**.
- **License**: WPT 3-Clause BSD **[read]**. Updates are frequent (Jul to Nov 2026: frameset-ok and U+FFFD, the form pointer in templates, nobr, PI errors) **[read]**: a pinned commit, moved on purpose.
- **Others run it**: html5ever vendored the WPT copy (Oct 28, 2026) and skips 2 tests (selectedcontent); Ladybird reimported (Jun 24, 2026); lexbor "passes all tree construction tests"; Firefox's mochitest has 3 known failures **[read]**.

## How shipped engines do it

| | Blink | WebKit | Firefox | Ladybird | html5ever | lexbor |
|---|---|---|---|---|---|---|
| Language | C++ | C++ | Java (Validator.nu) translated to C++ | Rust since May 2026 (C++ tree builder removed) | Rust | C |
| Shape | Per token type, `switch` on mode | As Blink | One `startTag`/`endTag`, `switch` on mode then tag group | One function per mode, 21-value enum | One nested `match` | One C file per mode, `switch` on tag id |
| Known tags | Enum, 136 | Generated `ElementName` | 209 atoms with groups | Generated | Atoms | Ids, 199 |
| To the DOM | Directly; text held as pending | Queue of tasks | Queue of tree ops with placeholder handles (off the main thread); direct for `innerHTML` | Calls into C++ DOM with handles | `TreeSink` trait | Directly |
| Depth limit | 512: past it nodes go to the parent's parent | 512: pops the stack, inserts as a sibling | 512: stack positions past 511 use 511 (copied from Blink, named so) | none | 512, only the top 512 of the stack (Nov 3, 2026) | none |
| Scope checks | Linear walk; "p in button scope" cached per stack entry | Linear; templates counted | Linear | Linear | Linear, top 512 | Linear; p scope cached lazily |
| Adoption agency | 8 / 3 | 8 / 3 | 8 / 3 | 8 / 3 (a `u8` counter that can wrap past 255) | 8 / 3 | 8 / 3 |
| Text | Coalesced, flushed before other inserts | Split every 65536 chars ("contradicts HTML5 spec") | Buffered, one append | Coalesced, no copy | Appended; the sink joins | Appended to the last text node |

All **[read]** in the folders above. Details:

- **Why a depth limit**: Firefox's comment: "the frame constructor uses recursive algorithms… especially a problem on Windows… protection against author incompetence—not against malice". html5ever's: several algorithms "have quadratic complexity, including the adoption agency, which generates an O(n**2) DOM", hence 512 **[read]**.
- **Speed tricks** **[read]**: Blink keeps raw text pending across flushes ("avoids O(n^2) string copies") with a backoff so a long `<pre>` still shows as it loads; interns whitespace-only text as atoms; checks Noah's Ark quickly before comparing attributes; an `innerHTML` fast path that gives up at the depth limit.
- **Speed numbers**: Chrome's "Parse HTML" about 7 ms per MB on a laptop (about 150 MB/s), 88 ms per MB on a low-end phone, 7 sites with JS off ([DebugBear](https://www.debugbear.com/blog/html-parser-throughput), Aug 2026); lexbor's author: 466 pages, MyHTML 0.51 s, libhubbub 2.2 s, html5ever 4.5 s, Gumbo 6.1 s ([benchmark](https://lexborisov.github.io/benchmark-html-parsers), undated). No Firefox or Ladybird figures found **[read]**.
- **Security** **[read]**: the bugs cluster where script runs in the middle of tree building, not in the adoption agency: Firefox CVE-2026-2775 (appending a node that already had a parent, via custom elements) and its follow-ups, CVE-2018-18500 (custom elements during the tree-op flush); Chromium's stale token after a self-closing insert (2015), custom elements kept out of the formatting list (2026); lexbor CVE-2026-29079 (a fragment-parser cast mixing node types). Defences: release asserts on buffer bounds, fallible allocation marking the parser broken (Firefox), lexbor's 200 million pages under ASAN.
- **No limit on attribute count** in any of them **[inf, from grep]**.

## How engines store DOM nodes

| | Blink | WebKit | Firefox | Ladybird | Servo |
|---|---|---|---|---|---|
| Node | 56 B **[inf]** | about 96 B **[inf]** | abstract | 96 B (static_assert) | 136 B |
| Element | 80 B | about 136 B **[inf]** | 136 B (static_assert) | 296 B | 280 B |
| Text | about 64 B **[inf]** | about 104 B **[inf]** | 128 B | 128 B | 168 B |
| Pointers in the tree | 4 B compressed | 8 B | 8 B | 4 B compressed (Oct 2026) | 8 B |
| Child links | parent, first, prev, next; the first child's prev is the last child | parent, first, last, prev, next | as Blink, plus a child count | parent, first, last, next, prev | as Ladybird, plus a count |
| Node document | through the tree scope | tree scope | through NodeInfo | a field | a field |
| Lifetime | Oilpan GC | refcount | refcount + cycle collector | LibGC, moving | SpiderMonkey GC |

Sizes from `SameSizeAsNode` structs and static_asserts: Blink node.cc, element.h; WebKit Node.cpp, Element.cpp; Firefox Element.cpp ("mozjemalloc uses a 16 byte quantum"); Ladybird DOM/Node.cpp, Element.cpp, Text.cpp; Servo tests/unit/script/size_of.rs.

- **Children are linked siblings in all five** **[read]**. Index lookups: Firefox caches an array only for parents of 32 children or more (a hash map from 128); Blink and WebKit remember the last index used; Ladybird stamps each element's index with its parent's child-list generation, which appending never changes, so a parser invalidates nothing.
- **Rare data split out** **[read]**: Blink's NodeRareData ("most Elements set only 0–3 of the 50+ possible fields") as a bitmap and sorted slots; WebKit keeps 16 flag bits in the rare-data pointer's top; Firefox's slots capped at 128 B by static_assert.
- **Attributes** **[read]**: Blink and WebKit share one immutable block between elements parsed with identical attributes (a per-document cache keyed by name and the raw attribute bytes), copied on first write: "3.6% improvement on Parser/html5-full-render:malloc" ([WebKit bug 94990](https://bugs.webkit.org/show_bug.cgi?id=94990), 2012), no MB figure. Firefox's AttrArray: one allocation, attributes inline after a header holding a subtree bloom filter. Ladybird and Servo keep a list per element.
- **Names** **[read]**: interned qualified names (Blink, WebKit, Ladybird), or Firefox's NodeInfo, shared by every element with that name, namespace and prefix and also giving the document. Static atoms: Blink 156 tags, 407 attributes; WebKit 152 and 467; Firefox about 2600 of all kinds.
- **Text** **[read]**: all five store text one byte per character when it allows (Firefox below 256, Ladybird ASCII, Blink and WebKit Latin-1); Firefox points whitespace-only text (up to 7 newlines then 50 spaces or tabs) and single characters into static buffers, no allocation.
- **Moves to a GC heap** **[read]**: Ladybird's "monster patch" made the DOM GC-allocated (Aug 2022, 300+ files, +4759/−4230 lines, "a fair amount of hacks and band-aids") after two years of refcounting and breaking cycles by hand; in 2026 its pointers became 32-bit offsets ("211 ms either way", Octane unchanged; YouTube's watch page the biggest heap at 339 MiB) and its collector moves nodes. Blink moved for cycle leaks and use-after-frees where refcounting was skipped for speed ([v8.dev](https://v8.dev/blog/oilpan-library)); its pointer compression cut Blink's memory 21% at the median on Windows ([v8.dev](https://v8.dev/blog/oilpan-pointer-compression)).
- **What makes the later move cheap** **[inf]**: every node made by one factory; plain non-owning pointers inside the tree behind one typed wrapper, so its width and the collector's rewriting can change in one place; no owning pointers handed out, no reliance on destructor order; a visit-the-edges hook per class from the start.
- **Page sizes** **[read]**: Web Almanac 2024, mobile: median 594 elements, p90 1716, p25 342 ([markup](https://almanac.httparchive.org/en/2024/markup)); Lighthouse's dom-size scored 818 (p10) and 1400 (median). No depth statistics found.
- **What the parser needs from the DOM** **[read]**: Document (mode: no-quirks, quirks, limited-quirks), DocumentType, DocumentFragment, Element (namespace, prefix, local name, attribute list), Attr, Text, Comment, ProcessingInstruction (DOM §4.4 to §4.14); a template's contents, a fragment owned by the document's inert "template contents owner document".

## Options for Ocelot

Each is a choice for the user; cost is per page unless said.

**How the tree builder reaches the DOM.**

- **Directly (Blink, lexbor):** it calls `dom/` (layer 4; `html/`, also on 4 when read, moved to layer 5 above it, since a folder includes only from lower layers). Simplest; nothing queued. Parsing off the main thread later would need a queue (Firefox's), added then.
- **A sink interface (html5ever, Ladybird):** testable with a fake tree, one more layer of calls per node.

**Node storage now, ready for the GC heap.**

- **Each document's nodes from one factory into an arena, freed with the document:** no frees or refcounts, no recursion when a deep tree dies; nodes the adoption agency moves stay valid. Without JS nothing deletes nodes, so the arena loses nothing; phase 7's heap replaces the arena behind the same factory. Tree links as plain pointers behind one wrapper type.
- **Owning pointers (`std::unique_ptr` children):** familiar, but a 512-deep tree dies by recursion, and the GC move rewrites every owner, Ladybird's monster patch.

**Tree links.**

- **Parent, first child, next, previous-or-last (Blink, Firefox):** 4 pointers.
- **Plus an explicit last child (WebKit, Ladybird):** 5, simpler code, 8 B more per node.

**Names.** A generated table of the known tag and attribute names (Blink's 136 tags, Firefox's 209 with groups), each element holding a pointer to an interned (namespace, local name) entry, shared by every element of that name; unknown names interned per document. The tree builder's rules compare ids, not strings. The alternative, strings per element, is Ladybird's 296-byte element.

**Attributes.** A vector per element, as Firefox, Ladybird, Servo; Blink's shared blocks (3.6% of mallocs on one benchmark) later if a profile asks.

**Text.** UTF-16 (`std::u16string`) as the DOM's spec and CLAUDE.md say; the one-byte form all five engines use, and shared whitespace text, later with a measurement.

**The depth limit.** All four that limit chose 512 for layout's recursion, not the parser's. Blink's (nodes past it go to the parent's parent; Firefox copied it on purpose) or html5ever's (only the top 512 of the stack seen). Either is a spec difference with a comment (rule 4).

**Scripting.** No JS: every `<script>` marked already started, and each unflagged test run with the flag off and on: 1931 × 2 + 28 + 8 = 3898 runs, 6 tests waiting for JS.

**The tests.** WPT's 62 `.dat` files fetched at a pinned commit by their raw URLs with a checksum each (the whole WPT archive is far bigger than the folder), read by a C++ runner, the tree printed in the tests' format, errors counted only.

**What it costs** **[inf]**: per token, a mode's `switch` and at most a walk of the stack (at most 512 deep) for a scope check; the adoption agency at most 8 rounds of such walks. With 8-byte pointers a node is about 48 B, an element about 80 B plus its attributes, a text node about 80 B plus its text; a median page (594 elements, about twice as many nodes) is about 150 KB. Nothing runs once the page is parsed, idle or in the background.
