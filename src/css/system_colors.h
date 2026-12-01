#pragma once

#include "base/pixel_buffer.h"

#include <array>

// https://drafts.csswg.org/css-color-4/#css-system-colors with Chromium's values (docs/research/COLOR_SCHEME.md):
// the page's colours and the window's around it share them.
namespace css {

// https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop: the schemes a page or the user can pick.
enum class ColorScheme { dark, light };

// The CSS keywords, as settings.cfg and set take them.
inline constexpr std::array<const char*, 2> colorSchemeNames = {"dark", "light"};

// Canvas: the background of documents. Chromium's LayoutTheme::DefaultSystemColor: #121212 dark, #FFFFFF light.
constexpr base::Pixel canvasColor(ColorScheme scheme) {
    return scheme == ColorScheme::dark ? base::rgb(0x12, 0x12, 0x12) : base::rgb(0xFF, 0xFF, 0xFF);
}

// CanvasText: text on Canvas, and `color`'s initial value. Chromium's: #FFFFFF dark, #000000 light.
constexpr base::Pixel canvasTextColor(ColorScheme scheme) {
    return scheme == ColorScheme::dark ? base::rgb(0xFF, 0xFF, 0xFF) : base::rgb(0x00, 0x00, 0x00);
}

// https://drafts.csswg.org/css-color-adjust-1/#color-scheme-resolution: a page that declares no scheme gets the
// default, light, whatever the user prefers. No page can declare one before the CSS parser.
inline constexpr ColorScheme pageColorScheme = ColorScheme::light;

} // namespace css
