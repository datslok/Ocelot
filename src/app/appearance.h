#pragma once

#include "base/pixel_buffer.h"
#include "core/settings_visitor.h"

#include <array>

namespace app {

// The colour scheme the user prefers, the spec's way (docs/research/COLOR_SCHEME.md): pages will see it in
// prefers-color-scheme, and a page declaring no scheme still renders light. Here until the browser/ layer exists.
enum class ColorScheme { dark, light };

// The CSS keywords, as settings.cfg and set take them.
inline constexpr std::array<const char*, 2> colorSchemeNames = {"dark", "light"};

struct AppearanceSettings {
    ColorScheme colorScheme = ColorScheme::dark;
};

void visit(AppearanceSettings& settings, core::SettingsVisitor& visitor);

// The Canvas system colour (CSS Color 4): what the window shows behind everything. Chromium's values.
base::Pixel canvasColor(ColorScheme scheme);

// The CanvasText system colour: text on the Canvas, and `color`'s initial value. Chromium's values.
base::Pixel canvasTextColor(ColorScheme scheme);

} // namespace app
