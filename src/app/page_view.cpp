#include "app/page_view.h"

#include "layout/block_layout.h"
#include "paint/raster.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace app {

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
    laidOutWidth = width;
    laidOutHeight = height;
    ++layouts;
}

void PageView::paint(base::PixelBuffer& buffer, base::Rect damage) {
    if (!hasPage()) {
        return;
    }
    if (buffer.width() != laidOutWidth || buffer.height() != laidOutHeight) {
        layOut(buffer.width(), buffer.height());
    }
    paint::rasterize(list, {}, damage, buffer, {.fonts = fonts, .cache = cache, .gamma = gamma});
}

} // namespace app
