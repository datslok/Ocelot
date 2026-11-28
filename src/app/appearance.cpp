#include "app/appearance.h"

namespace app {

void visit(AppearanceSettings& settings, core::SettingsVisitor& visitor) {
    visitor.choice("Color scheme", settings.colorScheme, colorSchemeNames);
}

base::Pixel canvasColor(ColorScheme scheme) {
    // Chromium's LayoutTheme::DefaultSystemColor: #121212 dark, #FFFFFF light.
    return scheme == ColorScheme::dark ? base::rgb(0x12, 0x12, 0x12) : base::rgb(0xFF, 0xFF, 0xFF);
}

base::Pixel canvasTextColor(ColorScheme scheme) {
    // Chromium's LayoutTheme::DefaultSystemColor: #FFFFFF dark, #000000 light.
    return scheme == ColorScheme::dark ? base::rgb(0xFF, 0xFF, 0xFF) : base::rgb(0x00, 0x00, 0x00);
}

} // namespace app
