#include "app/browser_settings.h"

namespace app {

core::SettingsWalk walkOf(BrowserSettings& settings) {
    return [&settings](core::SettingsVisitor& visitor) {
        visitor.group("Commands", [&] { platform::visit(settings.commands, visitor); });
        visitor.group("Window", [&] { platform::visit(settings.window, visitor); });
        visitor.group("Appearance", [&] { visit(settings.appearance, visitor); });
    };
}

} // namespace app
