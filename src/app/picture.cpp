#include "app/picture.h"

#include <vector>

namespace app {

Picture::Picture(platform::Window& window, const AppearanceSettings& appearance)
    : window(window), appearance(appearance) {}

void Picture::showWhole() {
    if (buffer.width() != window.width() || buffer.height() != window.height()) {
        buffer.resize(window.width(), window.height());
    }
    paintBackground();
    buffer.takeDamage();
    window.present(buffer, std::vector{buffer.bounds()});
}

bool Picture::showChanges() {
    if (canvasColor(appearance.colorScheme) != paintedBackground) {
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
    paintedBackground = canvasColor(appearance.colorScheme);
    buffer.fill(buffer.bounds(), paintedBackground);
}

} // namespace app
