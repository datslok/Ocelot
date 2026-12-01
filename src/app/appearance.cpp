#include "app/appearance.h"

namespace app {

void visit(AppearanceSettings& settings, core::SettingsVisitor& visitor) {
    visitor.choice("Color scheme", settings.colorScheme, css::colorSchemeNames);
}

} // namespace app
