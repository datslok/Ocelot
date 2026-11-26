#include "text/text_settings.h"

namespace text {

void visit(TextSettings& settings, core::SettingsVisitor& visitor) {
    // Chrome gives Skia 1 MB on low-end Android and 8 MB elsewhere; up to 1 GiB for anyone measuring.
    visitor.field("Glyph cache kilobytes", settings.glyphCacheKilobytes,
                  {.min = 0, .max = 1024 * 1024, .sliderMin = 256, .sliderMax = 16 * 1024, .unit = "KiB"});
}

} // namespace text
