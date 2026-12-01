#include "app/headless_settings.h"

namespace app {

void visit(HeadlessSettings& settings, core::SettingsVisitor& visitor) {
    // Up to 16384, beyond any screen and far inside LayoutUnit's range.
    visitor.field("Width", settings.width, {.min = 1, .max = 16384, .sliderMin = 320, .sliderMax = 3840, .unit = "px"});
    visitor.field("Height", settings.height,
                  {.min = 1, .max = 16384, .sliderMin = 240, .sliderMax = 2160, .unit = "px"});
}

} // namespace app
