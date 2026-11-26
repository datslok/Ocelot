#pragma once

#include "core/settings_visitor.h"

#include <cstdint>

namespace text {

struct TextSettings {
    // Skia's strike cache default (docs/research/RASTERIZER.md): 2 MiB holds thousands of glyphs at text sizes.
    std::int64_t glyphCacheKilobytes = 2048;
};

void visit(TextSettings& settings, core::SettingsVisitor& visitor);

} // namespace text
