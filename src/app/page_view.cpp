#include "app/page_view.h"

#include "layout/block_layout.h"
#include "paint/raster.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace app {

PageView::PageView(std::unique_ptr<dom::Document> page, const css::StyleSettings& styleSettings,
                   layout::FontFileSource& fontFiles, const text::TextSettings& textSettings)
    : document(std::move(page)), resolver(styleSettings), fonts(fontFiles),
      cache(static_cast<std::uint64_t>(std::max<std::int64_t>(textSettings.glyphCacheKilobytes, 0)) * 1024),
      gamma(textSettings.gamma, textSettings.contrast) {
    if (document) {
        boxes.emplace(*document, resolver);
    }
}

void PageView::layOut(int width, int height) {
    viewport =
        layout::layoutDocument(*boxes, layout::LayoutUnit::fromInt(width), layout::LayoutUnit::fromInt(height), fonts);
    list = paint::recordDisplayList(viewport);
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
