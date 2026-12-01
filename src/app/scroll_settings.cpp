#include "app/scroll_settings.h"

#include <algorithm>

namespace app {

void visit(ScrollSettings& settings, core::SettingsVisitor& visitor) {
    // Up to the largest buffer's side (base::maxPixelBufferSide).
    visitor.field("Line step", settings.lineStep,
                  {.min = 1, .max = 16384, .sliderMin = 1, .sliderMax = 200, .unit = "px"});
    // At least a tenth, so a page step always moves.
    visitor.field("Page share", settings.pageShare, {.min = 0.1, .max = 1});
    visitor.field("Wheel notch", settings.wheelNotch,
                  {.min = 1, .max = 16384, .sliderMin = 10, .sliderMax = 400, .unit = "px"});
}

int pageStep(int length, const ScrollSettings& settings) {
    return std::max(static_cast<int>(length * settings.pageShare), 1);
}

} // namespace app
