# CSS

Covers: `src/css/`, `tools/fetch_css_parsing_tests.py`, `tools/convert_css_parsing_tests.py`, `tools/test_convert_css_parsing_tests.py`

The CSS tokenizer, and computed style for phase 3's first page on screen: HTML's default rules matched by tag name, inheritance, em and the monospace size, until the CSS parser and cascade arrive (`ROADMAP.md`). Layer 5, beside `html/`, above `dom/`. The research and the user's pick (option C) are `docs/research/FIRST_LAYOUT.md`.

## The tokenizer (`css/tokenizer.h`)

CSS Syntax 3's §4 to the letter, step and section links in comments; the plan and the engines it follows are `docs/research/CSS_SYNTAX.md`.

- **Preprocessing first** (`css::preprocess`): CR LF, CR and FF to LF, NUL and lone surrogates to U+FFFD, into one UTF-16 buffer. The tokenizer reads only that, so a 0 marks the end of input and every surrogate is half of a pair, which counts as an ident code point.
- **On demand:** `next()` consumes one token (`UnicodeRanges::allowed` only for the unicode-range descriptor). Between tokens the state is an offset: a parser's mark is `offset()`, restoring it `rewindTo()`.
- **16-byte tokens with no values** (`css/token.h`): type, flags (`idHash`, `numberType`, `escaped`), start and end in the text, and a dimension's unit start, as Ladybird's. Offsets are 32 bits; longer text throws `std::length_error`, the caller's to refuse first.
- **Values read on request** by running the spec's consume step again over the token's text with a string to append to, so escapes are decoded in one place: `value`, `unit`, `unicodeRange`, `delim`; `valueIs` compares a name ASCII case-insensitively as a slice when nothing was escaped. `numericValue` reads the number's text with `from_chars`, rounded once; past a double's range infinite or 0 by the exponent's sign.
- **Parse errors** are recovered from as the spec says and not reported.
- **Cost:** CPU grows with the text read, each token once, plus a value each time asked; RAM a token at a time, the text held by the caller.

## The token stream (`css/token_stream.h`)

Syntax 3's token stream (§5.3) over the tokenizer, made on demand as Blink's, Firefox's and Ladybird's.

- **The index is an offset** in the text where the next token's tokenizing starts: a mark is one on a stack, restoring it rewinds the tokenizer, and the text between two indexes is what their tokens were read from (a declaration's original text).
- **One cached token:** the last read, with the offset it was read from, so `nextToken()` again or a restore to just before it costs no tokenizing.
- **End of file** is a zero-width token: consuming it leaves the index where it is. A restore or discard without a mark throws `std::logic_error`, a parser bug.
- The spec's "process" is the parser's `switch` on `nextToken().type`.

### Its tests

- **`tests/css_token_stream_test.cpp`:** the next token staying, the index as an offset, empty and the end of file repeated, marks as a stack, restored and discarded, a restore just after one token, no mark, whitespace and comments discarded, unicode ranges passed on.
- **`tests/css_parsing_tests_test.cpp`:** css-parsing-tests' `component_value_list.json` (50 tests), turned into lines at build time by `tools/convert_css_parsing_tests.py` (`build/third_party/css_parsing_tests/tests.txt`), each input's component values compared line for line. The tests follow the 2021 draft; the converter reads them as today's: unicode-range tokens only in tests marked to allow them, old match tokens (`~=`, `||`) as two delims, `eof-in-string` and `eof-in-url` as reported errors, and one test the draft changed (`DRAFT_CHANGES`: U+0080 and U+0081 are no longer ident code points). All 50 pass. `tests/css_token_lines.h` nests tokens into functions and blocks for printing until the parser does.
- **`tests/css_tokenizer_test.cpp`:** preprocessing, unicode ranges off by default and their values, today's non-ASCII list, code points past U+FFFF, escapes, the escaped flag, `url` named with escapes or capitals, `valueIs`, numbers and their edges, rewinding, the end of file repeated. **`tools/test_convert_css_parsing_tests.py`:** the converter's own.
- **`tests/quoted.h`** (the quoted strings of both converters' lines) is shared by the HTML and CSS tests through the test framework.

## Computed style (`css/computed_style.h`)

- **Two shared groups:** `InheritedStyle` (font family, size, weight and style, `white-space`'s two longhands, list style type, `tab-size` (a number of spaces, 8; lengths with the parser), `color`) and `BoxStyle` (display, margins, padding), as Firefox's style structs and Ladybird's groups. A `ComputedStyle` is two pointers to immutable groups and its index.
- **Values are computed:** lengths in px as `float`, em resolved, `bolder` a number, logical margins as physical sides for horizontal, left-to-right text.
- **Display** holds the values HTML's rules give, the table ones too; layout treats tables as blocks until phase 4.
- **`fontSizeIsMedium`** says the size is still the user's default: a child turning monospace then takes the monospace size (13 px), as Chrome and Firefox; a size set by em or `larger` clears it, so `code` in an `h1` keeps 32 px.

- **`color`** is opaque until the parser brings alpha; its initial value is `CanvasText` in the page's used scheme, which the resolver is made with.

## System colours (`css/system_colors.h`)

CSS Color 4's `Canvas` and `CanvasText` (`canvasColor`, `canvasTextColor`) for each `ColorScheme` (`dark`, `light`, the CSS keywords), Chromium's values: `#121212` and `#FFFFFF` dark, `#FFFFFF` and `#000000` light. `defaultColorScheme` is the UA default, light, which a page declaring no scheme renders in whatever the user prefers (CSS Color Adjust §2.3). The page and the window around it share these (`docs/research/COLOR_SCHEME.md`).

## A page's colour scheme (`css/color_scheme.h`)

- **`parseColorScheme(text)`:** `color-scheme`'s grammar, `normal | [ light | dark | <custom-ident> ]+ && only?`, keywords in any ASCII case; a `ColorSchemeValue`, `normal` or a `ColorSchemeSupport` (the light and dark listed, in order, and `soleSupport` from `only`, which sits at either end). A `<custom-ident>` is valid but left out, as it names no scheme; the CSS-wide keywords and `default` are not one. Words are split at CSS white space and checked as identifiers without escapes or comments, until the CSS parser's tokenizer.
- **`usedColorScheme(support, preference)`:** CSS Color Adjust §2.3's steps: no support, or none supported, gives `defaultColorScheme`; no preference the first; a supported preference wins, even over `only`; else the first. The overriding preference (step 5) waits for forced darkening.
- **`pageSupportedColorSchemes(document)`:** HTML's rule for `<meta name="color-scheme">`: the first HTML `meta` in tree order named `color-scheme` in any case, with a `content` that parses; a valid `normal` ends the search with no support. Run once a page is parsed; rerunning when a meta changes comes with scripts. Cost: a walk up to that meta, the whole tree without one.

## The default rules (`css/default_style.h`)

`defaultDeclarations(element)`: the declarations of HTML §15.3's rules whose selectors are tag names alone, in the sheet's order, section links in the comments; empty for other namespaces and unnamed tags. A table of one list a known local name, built once a process on first use. Rules needing attributes, combinators, pseudo-classes or properties not yet computed are named in the comments as waiting. The CSS parser replaces the table with the spec's sheet as text.

- **The view-source sheet** (`viewSourceDeclarations`): a view-source document's own rule, `pre { tab-size: 4 }`, applied after HTML's as Chromium's `view-source.css` (`docs/research/TAB_STOPS.md`); one rule, so matched directly rather than kept in a table.

## Resolving (`css/style_resolver.h`)

- **`resolve(element, parentStyle)`:** the cascaded value is each property's last declaration across HTML's rules then the view-source sheet (one origin and specificity, so order decides); one resolver styles one document; inherited properties take the parent's where none is declared; font size first, as the em of the lengths after it.
- **Sharing:** a cache keyed by (tag with rules, parent style index) gives siblings of one tag one style; a group equal to the parent's (inherited) or the initial one (box) is that pointer. Keys are indices, not addresses (rule 10). Cost: a lookup an element; RAM grows with distinct styles.
- **Ownership:** the resolver owns every style and group in deques, so pointers never move; they live as long as it.
- **`initialStyle()`** is the root's parent: initial values, `medium` the settings' size, `color` `CanvasText` in the scheme the resolver was made with (`defaultColorScheme` unless given); a new scheme takes a new resolver.
- **`anonymousBlock(parentStyle)`** (CSS 2.1 §9.2.1.1): the parent's inherited group, the rest initial but display block; cached by parent like the rest.
- **Settings** (`css/style_settings.h`, the `style` group): `style.defaultFontSize` 16 and `style.monospaceFontSize` 13, read as styles are made.

## Tests

`css_tests.exe` (`tests/style_resolver_test.cpp`, `tests/system_colors_test.cpp`, `tests/color_scheme_test.cpp`): the system colours; `color-scheme` values in order, `only` at either end, custom idents, what is not the grammar, §2.3's steps, the meta passed over without content, when invalid or of another name or namespace, in any case, and `normal` ending the search; `color`'s initial value in each scheme, inherited; `tab-size` 8, and 4 in a view-source document's `pre` only; chains of nested elements resolved one under the other, each section's rules, em against the parent and the element, the monospace size, bolder, inheritance, namespaces, the settings, and sharing counted by pointers and `styleCount()`.
