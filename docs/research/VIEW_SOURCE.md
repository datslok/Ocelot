# View source

A page's source shown in the window: `view-source:<file>` and Ctrl+U, phase 3 (`ROADMAP.md`). What the engines that ship it do, how they find each token in the source, what they colour, and the plan. Sources read Dec 1, 2026, in the engines' repositories (Chromium, gecko-dev, WebKit, Ladybird, Servo); **[unverified]** marks what was not checked in code.

## No spec

The HTML, Fetch and URL specs never name `view-source`. The only formal text is IANA's provisional registration ([view-source](https://www.iana.org/assignments/uri-schemes/prov/view-source), 2011), from an individual Internet-Draft that expired. Each engine does its own.

## The engines

| Engine | Shown as | Tokens from | Line numbers | Long lines |
|---|---|---|---|---|
| Chromium | A generated document laid out by the normal engine: `HTMLViewSourceDocument` builds `<table>` with a row per line, `td.line-number` and `td.line-content`, styled by `core/css/view-source.css` | The parser's `HTMLTokenizer`, driven by `HTMLViewSourceParser` with `track_attributes_ranges`; each token's start and end counted from the characters consumed | Shown: `attr(value)` on `.line-number::before`, 9px in a 31px gutter, not selectable | Not wrapped; a "Line wrap" checkbox, saved as `view_source.line_wrapping_enabled`, default false |
| Firefox | A generated DOM: `nsHtml5Highlighter` builds `<body id=viewsource>` with a `<span id=lineN>` per line (a `<pre>` until bug 1927404, Nov 2024), styled by `viewsource.css` | The parser's `nsHtml5Tokenizer`, calling the highlighter on each state change, which opens and closes spans by state pair | Shown: a CSS counter on `span[id]::before`, 5ch, `#ccc`, not selectable | `view_source.wrap_long_lines`, off on desktop; `view_source.tab_size` 4; `view_source.syntax_highlight` true |
| Ladybird | An HTML string from `Web::highlight_source()` (`LibWeb/Loader/SourceHighlighter.cpp`): `<pre class=html>`, a `<div class=line>` per line, spans for tokens, loaded in a new tab | The parser's `HTMLTokenizer`, tokens' start and end positions as line and column; `<script>` and `<style>` to the JS and CSS highlighters | Shown: a CSS counter, 2.5em | `white-space: pre`, no toggle |
| WebKit | No view-source mode since Feb 2014 ([bug 127233](https://bugs.webkit.org/show_bug.cgi?id=127233)); Safari's Show Page Source opens Web Inspector's editor (CodeMirror) | CodeMirror's own | The editor's | The editor's |
| Servo | Not supported ([servo#14308](https://github.com/servo/servo/issues/14308), open since 2016); the old network stack served it as `text/plain`, no colours | None | None | None |

## What they colour

| Token | Chromium light / dark | Firefox light / dark | Ladybird light / dark |
|---|---|---|---|
| Tag | rgb(136,18,128) / rgb(93,176,215) | purple / #f55e5e, bold | red / orangered |
| Attribute name | rgb(153,69,0) / rgb(155,187,220) | (the tag's) | darkorange / orange |
| Attribute value | rgb(26,26,166) / rgb(242,151,102) | blue / #97bbff | blue / deepskyblue |
| Comment | rgb(35,110,37) both | green / lightgreen, italic | green / lightgreen |
| Doctype | rgb(192,192,192) both | steelblue / lightgray, italic | (its own class) |
| Character reference | none | #ff4500 / #f18a65 | none |
| Parse error | none | a wavy red underline on rgba(231,116,113,.3) (bug 1850297, 2023) | darkred / red, wavy underline |

- **Links:** Chromium makes `src` and `href` values links, `javascript:` turned into `about:blank` ([crbug 808407](https://crbug.com/808407)); Ladybird only for http, https and file.
- **Text:** monospace, `white-space: pre`, tab size 4 in Chromium and Firefox (CSS's default is 8).
- **A non-HTML type:** Chromium starts the tokenizer in the PLAINTEXT state, so nothing is coloured.

## Where the source comes from

- **Not fetched again:** Chromium clones the last entry, "served from the cache" (`WebContentsImpl::ViewSource`); Firefox loads it "from the network cache", falling back to the URL; Ladybird keeps the decoded text on the document (`Document::source()`).
- **Decoded as the page was:** Chromium decodes with the document's decoder; Firefox carries a forced charset over.
- **Firefox's View Selection Source** shows the serialized DOM, not the bytes.
- **Large pages:** Chromium and Firefox build the view chunk by chunk as the source arrives; Ladybird in one pass. No size limit in any.

## Dark mode

All three follow the user's scheme: the view-source page declares `color-scheme: light dark` (Chromium as a meta, Firefox on `:root` since bug 1586529, 2022, Ladybird as a meta) and picks colours with `light-dark()` or `prefers-color-scheme`. A view-source page is the browser's own, so it opts in where a plain page would stay light (`COLOR_SCHEME.md`).

## The shortcut

Ctrl+U on Windows and Linux in both browsers; a table maps keys to commands.

- **Chromium matches a key code:** `{VKEY_U, EF_CONTROL_DOWN, IDC_VIEW_SOURCE}` in [accelerator_table.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/ui/accelerator_table.cc). On Windows the code is the OS virtual key (`ui/events/win/events_win_utils.cc`, `KeyboardCodeFromMSG`): it follows the printed letter on AZERTY and Dvorak, and non-Latin layouts (Russian, Greek) give their letter keys the US QWERTY letters. On Linux, `xkb_keyboard_layout_engine.cc` tries the key's Latin letter, then other installed layouts, then the US letter at the key's place.
- **Firefox matches a character:** `<key data-l10n-id="page-source-shortcut" modifiers="accel">` in `browser-sets.inc.xhtml`, the letter from the localisation; `KeyEventHandler.cpp` (`KeyEventMatched`) compares lower-cased characters. For a layout without Latin letters, Windows' `KeyboardLayout.cpp` adds the virtual key's letter as an alternative ("for Cyrillic keyboard layout"), so both browsers land on the same key.
- **Held down, it runs once in Chromium:** `browser_view.cc` drops a repeated accelerator unless its command is in `kRepeatableCommandIds` (find next, tab moves). Firefox's handler has no repeat filter **[unverified]**.
- **The page may take it:** a page sees Ctrl+U first and `preventDefault` keeps the browser's command from running. Only tab and window keys are reserved: Chromium's `kReservedCommandIds` (Ctrl+W, Ctrl+T, Ctrl+N, tab switching, exit), Firefox's `reserved="true"` (`GlobalKeyListener.cpp`).
- **SDL gives the same letters:** `SDL_HINT_KEYCODE_OPTIONS`' `latin_letters` (on by default, `SDL_hints.h`) makes a non-Latin layout's letter keys the US QWERTY letters in a key event's key code, which is our `KeyEvent::character`.

## What Ocelot takes

- **A generated document, as all three:** the source becomes a DOM (`html`, `body`, `pre`, the text) laid out and painted by the code a page uses, so view-source costs no second renderer and gains each layout feature for free. Cost: the decoded text as UTF-16 (2 bytes a character) and its few nodes, built only when asked; idle, nothing.
- **The page's own bytes and encoding:** the file read again, as Firefox falls back to, and decoded with the encoding parsing chose, so the source shows what the parser saw. Until a cache exists (phase 4), a file is read from disk.
- **The user's scheme:** a document says which schemes it supports; pages stay light, the view-source document supports both, so it follows `appearance.colorScheme`. This replaces the fixed `pageColorScheme` until the `color-scheme` property arrives with the CSS parser.
- **Tabs:** tab stops in preserved white space ([CSS Text 3 §4.2](https://drafts.csswg.org/css-text-3/#tab-size-property)), 8 spaces' width for pages, 4 for the source, as Chromium and Firefox.
- **Ctrl+U toggles** between the page and its source, as Chrome and Firefox open it; a key mapped to a command (CLAUDE.md rule 11), the first shortcut, where later ones go. With no tabs yet, the window shows one or the other.
- **Shortcuts by character, as Firefox:** a table of a letter, the modifiers held exactly, and a command; SDL's `latin_letters` set by us rather than left to its default, so non-Latin layouts match as in both browsers. Repeats are dropped, as Chromium. A reserved flag waits for the page's own key handling (phase 7), where an unreserved shortcut runs only if the page did not prevent it.
- **Toggling reads the file again:** as the source itself is (above). Cost: one read and parse a press, growing with the page; keeping both documents would double the page's RAM for a rare key.
- **Later, once selectors exist:** colours from the parser's own tokenizer as all three do (Chromium's way: each token's start and end offsets, spans with classes styled by a sheet), line numbers beside each line, unselectable, and a wrap setting off by default. Without scrolling (step 7), the window shows the source's top.
