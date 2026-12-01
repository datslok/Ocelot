#pragma once

#include "core/settings_visitor.h"

#include <cstdint>

namespace app {

struct HeadlessSettings {
    // The viewport --headless lays pages out in: 800 by 600, as WPT's reftests, Chromium's pixel tests and Ladybird's
    // dumps (docs/research/FIRST_LAYOUT.md).
    std::int64_t width = 800;
    std::int64_t height = 600;
};

void visit(HeadlessSettings& settings, core::SettingsVisitor& visitor);

} // namespace app
