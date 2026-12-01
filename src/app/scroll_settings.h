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
    // A wheel's notch at the system's default 3 lines: Chromium's 100 px (100/3 a line, app/wheel_scroll.h).
    std::int64_t wheelNotch = 100;
};

void visit(ScrollSettings& settings, core::SettingsVisitor& visitor);

// A page's step along an axis the window is length px long: its share, truncated, at least 1 px, as Chromium's
// CalculatePageStep (cc/input/scroll_utils.cc).
int pageStep(int length, const ScrollSettings& settings);

} // namespace app
