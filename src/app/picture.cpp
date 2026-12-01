#include "app/picture.h"

#include <vector>

namespace app {

Picture::Picture(platform::Window& window, const AppearanceSettings& appearance, ParagraphView& paragraph)
    : window(window), appearance(appearance), paragraph(paragraph) {}

void Picture::showWhole() {
    if (buffer.width() != window.width() || buffer.height() != window.height()) {
        buffer.resize(window.width(), window.height());
    }
    paintWhole();
    buffer.takeDamage();
    window.present(buffer, std::vector{buffer.bounds()});
}

bool Picture::showChanges() {
    if (css::canvasColor(appearance.colorScheme) != paintedBackground || paragraph.sizeChanged()) {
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
    paintedBackground = css::canvasColor(appearance.colorScheme);
    buffer.fill(buffer.bounds(), paintedBackground);
    paragraph.draw(buffer, css::canvasTextColor(appearance.colorScheme));
}

} // namespace app
