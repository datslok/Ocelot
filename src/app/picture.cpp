#include "app/picture.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace app {

namespace {

// What scrolling by dx, dy uncovers in bounds, as ScrollWindowEx's update region: rows across the whole width at the
// edge the page moves away from, then columns over the rows left, so no pixel is painted twice.
std::vector<base::Rect> uncoveredStrips(base::Rect bounds, int dx, int dy) {
    const int rows = std::min(std::abs(dy), bounds.height);
    const int columns = std::min(std::abs(dx), bounds.width);
    std::vector<base::Rect> strips;
    const base::Rect rowStrip{.x = 0, .y = dy > 0 ? bounds.height - rows : 0, .width = bounds.width, .height = rows};
    const base::Rect columnStrip{.x = dx > 0 ? bounds.width - columns : 0,
                                 .y = dy > 0 ? 0 : rows,
                                 .width = columns,
                                 .height = bounds.height - rows};
    for (const base::Rect& strip : {rowStrip, columnStrip}) {
        if (!strip.isEmpty()) {
            strips.push_back(strip);
        }
    }
    return strips;
}

} // namespace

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
    const paint::PageOrigin position = page.scrollPosition();
    if (position != paintedPosition) {
        moveBy(position.x - paintedPosition.x, position.y - paintedPosition.y);
    }
    const std::vector<base::Rect> damage = buffer.takeDamage();
    if (damage.empty()) {
        return false;
    }
    window.present(buffer, damage);
    return true;
}

bool Picture::scrollTo(paint::PageOrigin position) {
    return page.scrollTo(position);
}

// The page moved by dx, dy (scrolled down, it moves up): the kept pixels moved with it, the strips uncovered painted.
// The page is laid out at the buffer's size, as the paint that set paintedPosition left it, so no strip lays it out
// again and moves it.
void Picture::moveBy(int dx, int dy) {
    const std::vector<base::Rect> strips = uncoveredStrips(buffer.bounds(), dx, dy);
    std::int64_t uncovered = 0;
    for (const base::Rect& strip : strips) {
        uncovered += base::area(strip);
    }
    if (2 * uncovered >= base::area(buffer.bounds())) {
        paintWhole();
        return;
    }
    buffer.shift(-dx, -dy);
    for (const base::Rect& strip : strips) {
        page.paint(buffer, strip);
    }
    paintedPosition = page.scrollPosition();
}

void Picture::paintWhole() {
    if (page.hasPage()) {
        page.paint(buffer, buffer.bounds());
    } else {
        paintedBackground = css::canvasColor(appearance.colorScheme);
        buffer.fill(buffer.bounds(), paintedBackground);
    }
    // After the paint, whose layout may have clamped it.
    paintedPosition = page.scrollPosition();
}

} // namespace app
