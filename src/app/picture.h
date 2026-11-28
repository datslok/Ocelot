#pragma once

#include "app/appearance.h"
#include "app/paragraph_view.h"
#include "base/pixel_buffer.h"
#include "platform/window.h"

namespace app {

// What the window shows until pages paint (phase 3): the colour scheme's canvas and the milestone's paragraph on it,
// in CanvasText. It owns the pixel buffer, keeps it the window's size, and presents only what changed. All three must
// outlive it.
class Picture {
public:
    Picture(platform::Window& window, const AppearanceSettings& appearance, ParagraphView& paragraph);

    // Sizes the buffer to the window, paints it whole and shows it whole: at start, after a resize or when the window
    // was uncovered, and during a drag.
    void showWhole();

    // Paints what changed since (the colour scheme or the paragraph's size, each repainting whole) and shows only that.
    // Whether anything was shown.
    bool showChanges();

    const base::PixelBuffer& pixels() const {
        return buffer;
    }

private:
    void paintWhole();

    platform::Window& window;
    const AppearanceSettings& appearance;
    ParagraphView& paragraph;
    base::PixelBuffer buffer;
    base::Pixel paintedBackground = 0;
};

} // namespace app
