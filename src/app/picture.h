#pragma once

#include "app/appearance.h"
#include "app/page_view.h"
#include "base/pixel_buffer.h"
#include "dom/document.h"
#include "paint/raster.h"
#include "platform/window.h"

#include <memory>

namespace app {

// What the window shows: the page, painted in its used scheme (light unless it supports the user's), or without one
// the user's scheme's canvas. It owns the pixel buffer, keeps it the window's size, and presents only what changed. All
// three must outlive it.
class Picture {
public:
    Picture(platform::Window& window, const AppearanceSettings& appearance, PageView& page);

    // Sizes the buffer to the window, paints it whole and shows it whole: at start, after a resize (the page laid out
    // again at the new size) or when the window was uncovered, and during a drag.
    void showWhole();

    // Shows another document, or none, in the user's scheme: painted whole now, presented by the next showChanges.
    void showPage(std::unique_ptr<dom::Document> document);

    // Paints what changed since (a new colour scheme the page follows, or without a page its canvas, repainting whole;
    // a scroll, moving the picture) and shows only that. Whether anything was shown.
    bool showChanges();

    /*
     * Scrolls the page to position, clamped (PageView::scrollTo); whether it moved. The picture moves at the next
     * showChanges, once for every scroll since, as Chromium merges wheel events before a frame: the kept pixels moved
     * and only the strips uncovered painted (docs/research/SCROLLING.md), unless the strips reach half the window,
     * which is then painted whole, as Gecko did; then shown whole. Cost: one move of the window's pixels and the
     * strips' painting a turn of the loop.
     */
    bool scrollTo(paint::PageOrigin position);

    bool hasPage() const {
        return page.hasPage();
    }

    paint::PageOrigin scrollPosition() const {
        return page.scrollPosition();
    }

    const base::PixelBuffer& pixels() const {
        return buffer;
    }

private:
    void paintWhole();
    void moveBy(int dx, int dy);

    platform::Window& window;
    const AppearanceSettings& appearance;
    PageView& page;
    base::PixelBuffer buffer;
    base::Pixel paintedBackground = 0;
    // Where the page was scrolled to when last painted.
    paint::PageOrigin paintedPosition;
};

} // namespace app
