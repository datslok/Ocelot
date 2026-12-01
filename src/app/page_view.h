#pragma once

#include "base/pixel_buffer.h"
#include "css/color_scheme.h"
#include "css/style_resolver.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "layout/box_tree.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"
#include "paint/display_list.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/text_settings.h"

#include <cstddef>
#include <memory>
#include <optional>

namespace app {

/*
 * A page as the window shows it (docs/research/FIRST_LAYOUT.md): its DOM, styled and built into boxes once, laid out
 * in a viewport the buffer's size and recorded into a display list, then painted from the list. Laid out and recorded
 * again only when the buffer's size changes; shaping included, as nothing is kept between layouts until dirty layout
 * (ROADMAP.md). With no document there is no page and nothing is painted. Here until the page/ layer exists. The
 * settings and the font files must outlive it; the glyph cache's budget, gamma and contrast are the text settings' at
 * the start. Styled in its used colour scheme (css/color_scheme.h): the schemes it supports, found once, with the
 * user's preference. Cost: the page's DOM, styles, boxes, fragments and list; idle, nothing.
 */
class PageView {
public:
    PageView(std::unique_ptr<dom::Document> document, const css::StyleSettings& styleSettings,
             css::ColorScheme preferredScheme, layout::FontFileSource& fontFiles,
             const text::TextSettings& textSettings);

    bool hasPage() const {
        return document != nullptr;
    }

    // The document shown, or none.
    const dom::Document* shownDocument() const {
        return document.get();
    }

    // Shows another document, or none, styled in its used scheme for the user's preference and laid out at the next
    // paint. The old one's styles and boxes go before it does, as they point into it.
    void show(std::unique_ptr<dom::Document> page, css::ColorScheme preferredScheme);

    // The damaged rect of the buffer painted from the page's top-left, laid out again first if the buffer's size
    // changed since the last layout. Nothing without a page.
    void paint(base::PixelBuffer& buffer, base::Rect damage);

    // The user's preferred scheme now: when it changes the page's used scheme, the page is styled and boxed again and
    // laid out at the next paint, and true says it must be painted whole. A page that cannot use it costs nothing.
    bool followColorScheme(css::ColorScheme preferredScheme);

    // How many times it was laid out: tests check a repaint at one size does not lay out again.
    std::size_t layoutCount() const {
        return layouts;
    }

private:
    void layOut(int width, int height);
    void style();

    std::unique_ptr<dom::Document> document;
    const css::StyleSettings& styleSettings;
    std::optional<css::ColorSchemeSupport> supportedSchemes;
    css::ColorScheme usedScheme = css::defaultColorScheme;
    // Remade for a new scheme, the boxes pointing into its styles with it.
    std::optional<css::StyleResolver> resolver;
    std::optional<layout::BoxTree> boxes;
    layout::FontCache fonts;
    text::GlyphCache cache;
    text::MaskGamma gamma;
    layout::Fragment viewport;
    paint::DisplayList list;
    // The size laid out for; none before the first layout.
    int laidOutWidth = -1;
    int laidOutHeight = -1;
    std::size_t layouts = 0;
};

} // namespace app
