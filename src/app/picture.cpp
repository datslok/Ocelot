#include "app/picture.h"

#include <vector>

namespace app {

Picture::Picture(platform::Window& window, const AppearanceSettings& appearance, PageView& page)
    : window(window), appearance(appearance), page(page) {}

void Picture::showWhole() {
    if (buffer.width() != window.width() || buffer.height() != window.height()) {
        buffer.resize(window.width(), window.height());
    }
    paintWhole();
    buffer.takeDamage();
    window.present(buffer, std::vector{buffer.bounds()});
}

bool Picture::showChanges() {
    if (!page.hasPage() && css::canvasColor(appearance.colorScheme) != paintedBackground) {
        paintWhole();
    }
    const std::vector<base::Rect> damage = buffer.takeDamage();
    if (damage.empty()) {
        return false;
    }
    window.present(buffer, damage);
    return true;
}

void Picture::paintWhole() {
    if (page.hasPage()) {
        page.paint(buffer, buffer.bounds());
        return;
    }
    paintedBackground = css::canvasColor(appearance.colorScheme);
    buffer.fill(buffer.bounds(), paintedBackground);
}

} // namespace app
