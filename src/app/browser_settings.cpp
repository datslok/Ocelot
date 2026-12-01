#include "app/browser_settings.h"

namespace app {

core::SettingsWalk walkOf(BrowserSettings& settings) {
    return [&settings](core::SettingsVisitor& visitor) {
        visitor.group("Commands", [&] { platform::visit(settings.commands, visitor); });
        visitor.group("Window", [&] { platform::visit(settings.window, visitor); });
        visitor.group("Appearance", [&] { visit(settings.appearance, visitor); });
        visitor.group("Paragraph", [&] { visit(settings.paragraph, visitor); });
        visitor.group("Text", [&] { text::visit(settings.text, visitor); });
        visitor.group("HTML", [&] { html::visit(settings.html, visitor); });
        visitor.group("Style", [&] { css::visit(settings.style, visitor); });
        visitor.group("Headless", [&] { visit(settings.headless, visitor); });
    };
}

} // namespace app
