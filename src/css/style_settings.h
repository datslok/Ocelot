#pragma once

#include "core/settings_visitor.h"

namespace css {

struct StyleSettings {
    // `medium` and the monospace size, Chrome's and Firefox's defaults (docs/research/FIRST_LAYOUT.md).
    double defaultFontSize = 16;
    double monospaceFontSize = 13;
};

void visit(StyleSettings& settings, core::SettingsVisitor& visitor);

} // namespace css
