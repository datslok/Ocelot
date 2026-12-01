#include "app/picture.h"

#include <utility>
#include <vector>

namespace app {

Picture::Picture(platform::Window& window, const AppearanceSettings& appearance, PageView& page)
    : window(window), appearance(appearance), page(page) {}

void Picture::showWhole() {
    if (buffer.width() != window.width() || buffer.height() != window.height()) {
        buffer.resize(window.width(), window.height());
    }
    // Painted whole anyway, so whether the page took a new scheme does not matter here.
    page.followColorScheme(appearance.colorScheme);
    paintWhole();
    buffer.takeDamage();
    window.present(buffer, std::vector{buffer.bounds()});
}

void Picture::showPage(std::unique_ptr<dom::Document> document) {
    page.show(std::move(document), appearance.colorScheme);
    paintWhole();
}

bool Picture::showChanges() {
    if (page.hasPage() ? page.followColorScheme(appearance.colorScheme)
                       : css::canvasColor(appearance.colorScheme) != paintedBackground) {
        paintWhole();
    }
    const std::vector<base::Rect> damage = buffer.takeDamage();
    if (damage.empty()) {
        return false;
    }
    window.present(buffer, damage);
    return true;
}

bool Picture::scrollTo(paint::PageOrigin position) {
    if (!page.scrollTo(position)) {
        return false;
    }
    paintWhole();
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
