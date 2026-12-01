# `--headless <file> --dump dom`

Phase 2's last step (`ROADMAP.md`): a saved page's DOM printed without a window, the first caller joining sniffing, decoding and the tree builder. `CLOCK_HEADLESS.md` holds how browsers run headless; this file adds what five engines print as a DOM, how a document is loaded from bytes, the encoding of a local file with no declaration, writing the output, and the plan. Tags: **[read]** read in the spec, source or docs; **[inf]** inferred.

Sources, read Dec 1, 2026: the spec's [loading an HTML document](https://html.spec.whatwg.org/multipage/document-lifecycle.html#navigate-html), [creating a Document](https://html.spec.whatwg.org/multipage/document-lifecycle.html#shared-document-creation-infrastructure) and [encoding sniffing](https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm) **[read]**; Chromium's `headless_command.js`, [headless_command_handler.cc](https://chromium.googlesource.com/chromium/src/+/main/components/headless/command_handler/headless_command_handler.cc), [text_encoding_detector.cc](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/platform/text/text_encoding_detector.cc), [mime_util.cc](https://chromium.googlesource.com/chromium/src/+/main/net/base/mime_util.cc), [file_url_loader_factory.cc](https://chromium.googlesource.com/chromium/src/+/main/content/browser/loader/file_url_loader_factory.cc) **[read]**; Firefox's [nsHtml5StreamParser.h](https://searchfox.org/mozilla-central/source/parser/html/nsHtml5StreamParser.h), [bug 1071816](https://bugzil.la/1071816), [chardetng](https://hsivonen.fi/chardetng/), the [Layout Debugger](https://firefox-source-docs.mozilla.org/layout/LayoutDebugger.html) **[read]**; WebKit's `InjectedBundlePage.cpp` and [TextResourceDecoder.cpp](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/loader/TextResourceDecoder.cpp) **[read]**; Ladybird's `Application.cpp`, `ConnectionFromClient.cpp`, `Dump.cpp`, `test-web/main.cpp`, [HTMLEncodingDetection.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWeb/HTML/Parser/HTMLEncodingDetection.cpp) **[read]**; Servo's [DiagnosticsLoggingOption](https://doc.servo.org/servo/enum.DiagnosticsLoggingOption.html) **[read]**; Microsoft's [_setmode](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/setmode) and [freopen](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/freopen-wfreopen) **[read]**.

## What engines print as a DOM

| Engine | Flag | Prints | When | Where |
|---|---|---|---|---|
| Chrome | `--dump-dom` (headless Chrome and `chrome-headless-shell`) | HTML: the doctype serialized on its own line, then `document.documentElement.outerHTML`, through JS over DevTools; nodes outside `<html>` dropped **[inf]** | The main frame's `load`, raced against `--timeout`; then `--virtual-time-budget` if given | stdout, `std::cout << dump << std::endl`, no binary mode, so CRLF on Windows **[inf]** |
| Firefox | None shipped; `--dump-content` in the Layout Debugger (debug builds) | Gecko's own content tree, not HTML **[inf]** | After load | Not stated |
| WebKit | None on the command line; a test calls `testRunner.dumpAsText()` and others | The page's text, the render tree, or a web archive; "dumpAsMarkup" tests print `innerHTML` through JS | Load finished, or `notifyDone()` after `waitUntilDone()` | The test runner's output |
| Ladybird | `--headless=text\|layout-tree\|screenshot` | `text`: the body's innerText; `layout-tree`: its layout dump; the DOM only through a debug request (`Dump.cpp`: two spaces a level, `<html:div id=x>`, text in quotes) | `on_load_finish`, no timer | stdout (`outln`), errors to stderr with exit 1 |
| Servo | `-Z style-tree` | Its debug tree, after every restyle | Each restyle | Log |

- **Only Chrome dumps a DOM for users,** and as HTML serialization. Every engine-internal dump is a private indented tree; none uses html5lib's `| ` format, which html5ever and Ladybird use only to run the `.dat` tests **[read]**.
- **Test runners compare text or layout,** not serialized DOMs: Ladybird's six kinds are Text, Layout, Accessibility, Ref, Screenshot and Crash, each failure writing `.expected`, `.actual` and `.diff` files **[read]**.
- **They dump at the load event.** Without scripts, images or styles, that comes as soon as parsing stops **[inf]**.

## Loading a document from bytes

**The loader:** "load an HTML document" creates the Document ("html", "text/html", its URL, readiness "loading"), creates a parser, and on each networking task fills the parser's input byte stream with the bytes fetched; when none remain, it queues the end of the stream **[read]**. A local file read whole is one task and the end **[inf]**.

**The parser:** sets the document's encoding from the sniffing algorithm "immediately"; the tree builder sets quirks mode from the doctype **[read]**. Both are ours already (`encoding.md`, `tree-builder.md`).

**Reading the file:** Chromium streams it through a pipe of 512 KiB (2 MiB where allowed), reading 1024 bytes first to sniff a MIME type when the extension names none; Firefox buffers up to 4 MB of a local file (`LOCAL_FILE_UTF_8_BUFFER_SIZE`, 50 MB in Firefox 66) and reads 1024 bytes at a time. Neither sets a page size limit **[read]**.

**The type:** Chromium maps `html, htm, shtml, shtm` to `text/html` and `xhtml, xht, xhtm` to `application/xhtml+xml`, then asks the OS, then sniffs **[read]**. We have no XML parser.

## A local file declaring no encoding

The spec's step 8 lets the UA "autodetect the character encoding from applying frequency analysis or other algorithms", noting "Files from the local file system that contain bytes with values greater than 0x7F which match the UTF-8 pattern are very likely to be UTF-8"; step 9 is the default, tentative **[read]**.

| Engine | A file: page with no BOM, header or meta |
|---|---|
| Firefox 66 on | Buffers the file (4 MB now); no UTF-8 error means UTF-8, else chardetng (73 on), which may say UTF-8 only for file: "because the entire content can be assumed to be present up front" |
| Chrome | Compact Encoding Detection on the first chunk; a UTF-8 result rejected except for local resources (`!is_local_resource && encoding == UTF8`); else the locale's default |
| WebKit | No file: rule; the detector only when enabled; else the locale's default (Latin-1 if invalid) |
| Ladybird | chardetng with `allow_utf8_detection = scheme == "file"`; default UTF-8 |

So **all but WebKit read a valid UTF-8 local file as UTF-8.** A whole-file check is one pass and needs no tables; chardetng-like detection of legacy encodings is a separate, larger piece (frequency tables per language), and only network pages without a declaration need it.

## Writing the output

- **To a file:** `CLAUDE.md`'s form, `--dump dom <out>`, as `--dump png <out>` will be. A file opened `"wb"` writes LF on every OS.
- **To stdout,** as Chrome and Ladybird: the Windows C runtime turns LF into CRLF in text mode; `_setmode(_fileno(stdout), _O_BINARY)` stops it, an OS call so only in `platform/` (rule 8). `std::freopen(nullptr, "wb", stdout)` is the standard's way, but which mode changes work is implementation-defined, and Windows' runtime treats the null path as an invalid parameter and by default crashes **[read]**.

## Where Ocelot stands

- **Built:** `sniffEncoding` (BOM, transport, the head scan, the fallback), `makeDecoder` with chunked decoding, `TreeBuilder` with `appendInput` in chunks and `setEncoding` for the meta step, `parseDocument` over whole text (the tests' way in), `dom::printTree` in html5lib's format, checked by 3898 WPT runs.
- **Missing:** a function from bytes to a Document; `--headless` and `--dump` in the launch options; scripts (phase 7), so the scripting flag is off and `noscript`'s contents parse as elements.

## Options

**The format:**

- **A. html5lib's tree (recommended):** `printTree` as it is. Exact (namespaces, template contents, every text node apart, comments and doctypes anywhere), the format our 3898 runs already check, so a dump can be pasted into a `.dat` test. Not HTML: a browser can't open it.
- **B. HTML serialization, Chrome's:** the spec's [serializing HTML fragments](https://html.spec.whatwg.org/multipage/parsing.html#serialising-html-fragments), new code that `innerHTML` and `outerHTML` need anyway (phase 7). Hides what a parse made: adjacent text merges on re-parse, and some trees don't re-parse the same (a `<p>` inside a misnested table, for one). A later `--dump html` can add it beside A.

**A local file declaring no encoding:**

- **C. UTF-8 when the whole file is valid UTF-8, else the fallback setting (recommended),** as Firefox 66, Chrome and Ladybird do for file:. Spec step 8. One extra pass over the bytes, only when nothing declares an encoding.
- **D. The fallback setting alone** (windows-1252), as WebKit: a UTF-8 page saved without a meta shows mojibake (`Ã©` for `é`).

**The output:** **E. a file only (recommended)** for now, `CLAUDE.md`'s form, no OS code; **F. stdout when `<out>` is left out,** with a binary-mode function in `platform/`.

## The plan (A, C, E)

A, C and E, the user's pick. Pieces in `ROADMAP.md`.


- **`html::parseDocumentBytes`** in `html/`: sniff (the UTF-8 check as step 8 when the caller says the bytes are a whole local file), `setEncoding`, then decode and feed the tree builder in chunks of 64 KiB, so the UTF-16 copy never holds the whole page: the input stream drops what it consumed. `parseDocument` over text stays for the tests.
- **`--headless <file> --dump dom <out>`** in `app/`: read the file whole (std::ifstream, no OS header), parse with the scripting flag off and `html.fallbackEncoding`, write `printTree` with `"wb"`, exit 0; a file that can't be read or written exits 1 naming it, wrong options 2 (`main`'s codes). `.xhtml`, `.xht` and `.xml` refused until an XML parser exists, Chromium's table.
- **Tests:** the bytes function (BOM, a meta, a late meta ignored, valid and invalid UTF-8 without a declaration, a character split across a 64 KiB chunk boundary), the options parser, and one saved page dumped against an expected file.
- **Cost:** grows with the page: its bytes, one chunk of UTF-16 and the DOM; the UTF-8 check is one pass over bytes already in memory. Nothing runs before or after; no window, no idle cost.
