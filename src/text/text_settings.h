#pragma once

#include "core/settings_visitor.h"

#include <cstdint>

namespace text {

struct TextSettings {
    // Skia's strike cache default (docs/research/RASTERIZER.md): 2 MiB holds thousands of glyphs at text sizes.
    std::int64_t glyphCacheKilobytes = 2048;
    // How glyph edges are blended (text/mask_gamma.h): Chromium's values on Windows, the sRGB curve (0) and full
    // contrast, to be tuned by eye.
    double gamma = 0;
    double contrast = 1;
};

void visit(TextSettings& settings, core::SettingsVisitor& visitor);

} // namespace text
