#pragma once

#include "core/settings_visitor.h"

#include <cstdint>

namespace app {

// How far each scroll moves (docs/research/SCROLLING.md, "How far each input moves").
struct ScrollSettings {
    // A line: Chromium's and WebKit's 40 px (kPixelsPerLineStep).
    std::int64_t lineStep = 40;
    // A page as a share of the viewport, the rest kept on screen: Chromium's 0.875 on Windows. No study measures the
    // overlap a page should keep; Firefox keeps 10% at most, WebKit 20%.
    double pageShare = 0.875;
};

void visit(ScrollSettings& settings, core::SettingsVisitor& visitor);

} // namespace app
