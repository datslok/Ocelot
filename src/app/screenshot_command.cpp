#include "app/screenshot_command.h"

#include "app/write_file.h"
#include "image/png_writer.h"

#include <cstdint>
#include <string>
#include <vector>

namespace app {

void addScreenshotCommand(core::CommandRegistry& registry, Picture& picture) {
    registry.add("screenshot", "screenshot <file>", "Saves the window's picture as a PNG file.",
                 [&picture](const core::CommandArguments& arguments) {
                     if (arguments.size() != 1) {
                         return core::commandError("screenshot takes one file name");
                     }
                     picture.showChanges();
                     const base::PixelBuffer& pixels = picture.pixels();
                     if (pixels.width() == 0 || pixels.height() == 0) {
                         return core::commandError("The window has no pixels to save (minimised)");
                     }
                     const std::string& path = arguments.front();
                     if (!writeFile(path, image::encodePng(pixels))) {
                         return core::commandError("Could not write " + path);
                     }
                     return core::commandOk("Saved " + std::to_string(pixels.width()) + "x" +
                                            std::to_string(pixels.height()) + " to " + path);
                 });
}

} // namespace app
