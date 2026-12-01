#include "app/page_view.h"

#include "layout/block_layout.h"
#include "layout/scrolling_area.h"
#include "paint/raster.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

namespace app {

namespace {

// Window.scroll()'s steps 7 and 8 (https://drafts.csswg.org/cssom-view/#dom-window-scroll), in whole pixels.
paint::PageOrigin clamped(paint::PageOrigin position, paint::PageOrigin farthest) {
    return {.x = std::clamp(position.x, 0, farthest.x), .y = std::clamp(position.y, 0, farthest.y)};
}

} // namespace

PageView::PageView(std::unique_ptr<dom::Document> page, const css::StyleSettings& settings,
                   css::ColorScheme preferredScheme, layout::FontFileSource& fontFiles,
                   const text::TextSettings& textSettings)
    : styleSettings(settings), fonts(fontFiles),
      cache(static_cast<std::uint64_t>(std::max<std::int64_t>(textSettings.glyphCacheKilobytes, 0)) * 1024),
      gamma(textSettings.gamma, textSettings.contrast) {
    show(std::move(page), preferredScheme);
}

void PageView::show(std::unique_ptr<dom::Document> page, css::ColorScheme preferredScheme) {
    viewport = {};
    list = {};
    scrolled = {};
    maxScroll = {};
    boxes.reset();
    resolver.reset();
    document = std::move(page);
    supportedSchemes.reset();
    usedScheme = css::defaultColorScheme;
    if (document) {
        supportedSchemes = css::pageSupportedColorSchemes(*document);
        usedScheme = css::usedColorScheme(supportedSchemes, preferredScheme);
        style();
    }
}

void PageView::style() {
    boxes.reset();
    resolver.emplace(styleSettings, usedScheme);
    boxes.emplace(*document, *resolver);
    // Laid out again at the next paint, whatever its size.
    laidOutWidth = -1;
    laidOutHeight = -1;
}

bool PageView::followColorScheme(css::ColorScheme preferredScheme) {
    if (!hasPage()) {
        return false;
    }
    const css::ColorScheme scheme = css::usedColorScheme(supportedSchemes, preferredScheme);
    if (scheme == usedScheme) {
        return false;
    }
    usedScheme = scheme;
    style();
    return true;
}

void PageView::layOut(int width, int height) {
    viewport =
        layout::layoutDocument(*boxes, layout::LayoutUnit::fromInt(width), layout::LayoutUnit::fromInt(height), fonts);
    list = paint::recordDisplayList(viewport, usedScheme);
    // Rounded to whole pixels as Chromium snaps its scroll size, so the last row is reachable when more than half of it
    // shows.
    const layout::ScrollingArea area = layout::scrollingArea(viewport);
    maxScroll = {.x = std::max(area.width.round() - width, 0), .y = std::max(area.height.round() - height, 0)};
    scrolled = clamped(scrolled, maxScroll);
    laidOutWidth = width;
    laidOutHeight = height;
    ++layouts;
}

bool PageView::scrollTo(paint::PageOrigin position) {
    if (!hasPage()) {
        return false;
    }
    constexpr int unknown = std::numeric_limits<int>::max();
    const paint::PageOrigin next =
        clamped(position, laidOutWidth < 0 ? paint::PageOrigin{.x = unknown, .y = unknown} : maxScroll);
    if (next == scrolled) {
        return false;
    }
    scrolled = next;
    return true;
}

void PageView::paint(base::PixelBuffer& buffer, base::Rect damage) {
    if (!hasPage()) {
        return;
    }
    if (buffer.width() != laidOutWidth || buffer.height() != laidOutHeight) {
        layOut(buffer.width(), buffer.height());
    }
    painted += base::area(base::intersection(damage, buffer.bounds()));
    paint::rasterize(list, scrolled, damage, buffer, {.fonts = fonts, .cache = cache, .gamma = gamma});
}

} // namespace app
