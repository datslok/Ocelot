#include "app/scroll_settings.h"

namespace app {

void visit(ScrollSettings& settings, core::SettingsVisitor& visitor) {
    // Up to the largest buffer's side (base::maxPixelBufferSide).
    visitor.field("Line step", settings.lineStep,
                  {.min = 1, .max = 16384, .sliderMin = 1, .sliderMax = 200, .unit = "px"});
    // At least a tenth, so a page step always moves.
    visitor.field("Page share", settings.pageShare, {.min = 0.1, .max = 1});
}

} // namespace app
