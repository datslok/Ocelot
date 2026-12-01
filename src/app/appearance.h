#pragma once

#include "core/settings_visitor.h"
#include "css/system_colors.h"

namespace app {

// The colour scheme the user prefers, the spec's way (docs/research/COLOR_SCHEME.md): pages will see it in
// prefers-color-scheme, and a page declaring no scheme still renders light. Here until the browser/ layer exists.
struct AppearanceSettings {
    css::ColorScheme colorScheme = css::ColorScheme::dark;
};

void visit(AppearanceSettings& settings, core::SettingsVisitor& visitor);

} // namespace app
