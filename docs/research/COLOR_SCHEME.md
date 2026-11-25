# Colour schemes: dark and light

How the specs and shipped browsers handle a user who prefers dark, what colours they paint, and what Ocelot takes. Read on Nov 25, 2026; line numbers approximate. Marked **[inf]**: a reading of the cited code, not something it states.

## The specs

- **The page colour scheme** ([css-color-adjust-1 §2](https://drafts.csswg.org/css-color-adjust-1/#preferred)): the user's preferred scheme "is then combined with the page's supported color schemes". Older pages assumed "the default (light) color scheme", so "Pages have to opt into color scheme support": with `<meta name=color-scheme content="light dark">` ([§2.1](https://drafts.csswg.org/css-color-adjust-1/#color-scheme-page), preferred over the property) or the `color-scheme` property (`normal | [ light | dark | <custom-ident> ]+ && only?`, inherited, [§2.2](https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop)).
- **Resolving it** ([§2.3](https://drafts.csswg.org/css-color-adjust-1/#color-scheme-resolution)): a page supporting no scheme gets the UA's default, marked defaulted; a preference the page supports wins; with the sole-support flag (`only`) the page's first scheme wins; an overriding preference (forced darkening, §2.5) wins next; else the page's first. **A page declaring nothing renders light even for a user who prefers dark.**
- **What it changes** ([§2.4](https://drafts.csswg.org/css-color-adjust-1/#color-scheme-effect)): scrollbars, form controls, system colours, `light-dark()`; on the root element "must affect the surface color of the canvas". An iframe whose scheme differs from its embedder's gets an opaque `Canvas` background; initial `about:blank` iframes stay transparent ([csswg-drafts#9624](https://github.com/w3c/csswg-drafts/issues/9624)).
- **`prefers-color-scheme`** ([Media Queries 5 §12.5](https://drafts.csswg.org/mediaqueries-5/#prefers-color-scheme)): `light | dark`, "reflects the user's desire"; the draft's value text speaks of the page colour scheme, and a new `ua-color-scheme` ([§12.5.1](https://drafts.csswg.org/mediaqueries-5/#ua-prefers-color-scheme)) reports the raw preference. Chrome and Firefox report the user's preference whatever the page declares [inf]; Firefox evaluates `prefers-color-scheme` apart from a content one ([media_features.rs](https://searchfox.org/mozilla-central/source/servo/components/style/gecko/media_features.rs)).
- **System colours** ([CSS Color 4 §6.2](https://drafts.csswg.org/css-color-4/#css-system-colors)): `Canvas` is the "Background of application content or documents", `CanvasText` its text; they "respond to the element color scheme", with no values given; pairs should meet WCAG AA contrast. `color`'s initial value is `CanvasText`.

## The colours browsers use

| Engine | Light `Canvas` / `CanvasText` | Dark `Canvas` / `CanvasText` | Source |
|---|---|---|---|
| Chromium | `#FFFFFF` / `#000000` | `#121212` / `#FFFFFF`; Field `#3B3B3B`, ButtonFace `#6B6B6B` | `LayoutTheme::DefaultSystemColor`, [layout_theme.cc](https://source.chromium.org/chromium/chromium/src/+/main:third_party/blink/renderer/core/layout/layout_theme.cc) |
| Firefox | `#FFFFFF` / `#000000` | `#1C1B22` / `#FBFBFE`, "Taken from in-content/common.inc.css's dark theme" | `GenericDarkColor`, [nsXPLookAndFeel.cpp](https://searchfox.org/mozilla-central/source/widget/nsXPLookAndFeel.cpp); [PreferenceSheet.cpp](https://searchfox.org/mozilla-central/source/layout/style/PreferenceSheet.cpp) makes it opaque |
| WebKit | white / black | macOS: `textBackgroundColor` / `textColor`, no fixed value | [RenderTheme.cpp](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/rendering/RenderTheme.cpp), [RenderThemeMac.mm](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/rendering/mac/RenderThemeMac.mm) |

**Before a page paints:** Chrome fills the view with `kColorWebContentsBackground`, the new tab page's colour, which follows the theme's toolbar ([contents_web_view.cc](https://source.chromium.org/chromium/chromium/src/+/main:chrome/browser/ui/views/frame/contents_web_view.cc)). Firefox's tab panel is `#f9f9fb` light, `#2b2a33` dark ([content-area.css](https://searchfox.org/mozilla-central/source/browser/themes/shared/tabbrowser/content-area.css)), and shows through the transparent initial `about:blank`.

## What Ocelot takes

- **The spec's way, dark by default** (the user's pick over forced darkening): `appearance.colorScheme` is `dark` or `light`. Pages will see it in `prefers-color-scheme`, as Chrome and Firefox report it; a page declaring no scheme still renders light; forced darkening may come later as a setting or plugin.
- **`Canvas` dark is Chromium's `#121212`** (the user's pick: neutral, where Firefox's leans purple), `CanvasText` `#FFFFFF`; light `#FFFFFF` and `#000000`.
- **Until pages paint, the window shows the scheme's `Canvas`;** the browser's own interface (phase 3) follows the scheme too.
