# CSS

Covers: `src/css/`

Computed style for phase 3's first page on screen: HTML's default rules matched by tag name, inheritance, em and the monospace size, until the CSS parser and cascade arrive (`ROADMAP.md`). Layer 5, beside `html/`, above `dom/`. The research and the user's pick (option C) are `docs/research/FIRST_LAYOUT.md`.

## Computed style (`css/computed_style.h`)

- **Two shared groups:** `InheritedStyle` (font family, size, weight and style, `white-space`'s two longhands, list style type, `color`) and `BoxStyle` (display, margins, padding), as Firefox's style structs and Ladybird's groups. A `ComputedStyle` is two pointers to immutable groups and its index.
- **Values are computed:** lengths in px as `float`, em resolved, `bolder` a number, logical margins as physical sides for horizontal, left-to-right text.
- **Display** holds the values HTML's rules give, the table ones too; layout treats tables as blocks until phase 4.
- **`fontSizeIsMedium`** says the size is still the user's default: a child turning monospace then takes the monospace size (13 px), as Chrome and Firefox; a size set by em or `larger` clears it, so `code` in an `h1` keeps 32 px.

- **`color`** is opaque until the parser brings alpha; its initial value is `CanvasText` in the page's scheme, black, as no page can declare one yet.

## System colours (`css/system_colors.h`)

CSS Color 4's `Canvas` and `CanvasText` (`canvasColor`, `canvasTextColor`) for each `ColorScheme` (`dark`, `light`, the CSS keywords), Chromium's values: `#121212` and `#FFFFFF` dark, `#FFFFFF` and `#000000` light. `pageColorScheme` is the scheme a page renders in: light, as a page declaring none does whatever the user prefers (CSS Color Adjust §2.3). The page and the window around it share these (`docs/research/COLOR_SCHEME.md`).

## The default rules (`css/default_style.h`)

`defaultDeclarations(element)`: the declarations of HTML §15.3's rules whose selectors are tag names alone, in the sheet's order, section links in the comments; empty for other namespaces and unnamed tags. A table of one list a known local name, built once a process on first use. Rules needing attributes, combinators, pseudo-classes or properties not yet computed are named in the comments as waiting. The CSS parser replaces the table with the spec's sheet as text.

## Resolving (`css/style_resolver.h`)

- **`resolve(element, parentStyle)`:** the cascaded value is each property's last declaration (one specificity, so order decides); inherited properties take the parent's where none is declared; font size first, as the em of the lengths after it.
- **Sharing:** a cache keyed by (tag with rules, parent style index) gives siblings of one tag one style; a group equal to the parent's (inherited) or the initial one (box) is that pointer. Keys are indices, not addresses (rule 10). Cost: a lookup an element; RAM grows with distinct styles.
- **Ownership:** the resolver owns every style and group in deques, so pointers never move; they live as long as it.
- **`initialStyle()`** is the root's parent: initial values, `medium` the settings' size.
- **`anonymousBlock(parentStyle)`** (CSS 2.1 §9.2.1.1): the parent's inherited group, the rest initial but display block; cached by parent like the rest.
- **Settings** (`css/style_settings.h`, the `style` group): `style.defaultFontSize` 16 and `style.monospaceFontSize` 13, read as styles are made.

## Tests

`css_tests.exe` (`tests/style_resolver_test.cpp`, `tests/system_colors_test.cpp`): the system colours; chains of nested elements resolved one under the other, each section's rules, em against the parent and the element, the monospace size, bolder, inheritance, namespaces, the settings, and sharing counted by pointers and `styleCount()`.
