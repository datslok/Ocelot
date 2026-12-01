#include "css/style_settings.h"

namespace css {

void visit(StyleSettings& settings, core::SettingsVisitor& visitor) {
    // Any size a page could ask for; the slider over sizes people read at.
    visitor.field("Default font size", settings.defaultFontSize,
                  {.min = 1, .max = 1000, .sliderMin = 9, .sliderMax = 72, .unit = "px"});
    visitor.field("Monospace font size", settings.monospaceFontSize,
                  {.min = 1, .max = 1000, .sliderMin = 9, .sliderMax = 72, .unit = "px"});
}

} // namespace css
