#include "text/text_settings.h"

namespace text {

void visit(TextSettings& settings, core::SettingsVisitor& visitor) {
    // Chrome gives Skia 1 MB on low-end Android and 8 MB elsewhere; up to 1 GiB for anyone measuring.
    visitor.field("Glyph cache kilobytes", settings.glyphCacheKilobytes,
                  {.min = 0, .max = 1024 * 1024, .sliderMin = 256, .sliderMax = 16 * 1024, .unit = "KiB"});
    // Below Skia's limit of 4, which its 2.6 fixed point cannot hold; Chromium uses 0 (sRGB) to 1.4.
    visitor.field("Gamma", settings.gamma, {.min = 0, .max = 3.98, .sliderMax = 3});
    visitor.field("Contrast", settings.contrast, {.min = 0, .max = 1});
}

} // namespace text
