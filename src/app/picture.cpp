#include "app/picture.h"

#include <cstdint>
#include <vector>

namespace app {

namespace {

base::Pixel colorOf(const platform::BackgroundSettings& background) {
    // The settings' limits keep each channel within 0 to 255.
    return base::rgb(static_cast<std::uint8_t>(background.red), static_cast<std::uint8_t>(background.green),
                     static_cast<std::uint8_t>(background.blue));
}

} // namespace

Picture::Picture(platform::Window& window, const platform::BackgroundSettings& background)
    : window(window), background(background) {}

void Picture::showWhole() {
    if (buffer.width() != window.width() || buffer.height() != window.height()) {
        buffer.resize(window.width(), window.height());
    }
    paintBackground();
    buffer.takeDamage();
    window.present(buffer, std::vector{buffer.bounds()});
}

bool Picture::showChanges() {
    if (colorOf(background) != paintedBackground) {
        paintBackground();
    }
    const std::vector<base::Rect> damage = buffer.takeDamage();
    if (damage.empty()) {
        return false;
    }
    window.present(buffer, damage);
    return true;
}

void Picture::paintBackground() {
    paintedBackground = colorOf(background);
    buffer.fill(buffer.bounds(), paintedBackground);
}

} // namespace app
