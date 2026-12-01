#pragma once

#include "layout/box.h"
#include "layout/layout_unit.h"
#include "text/loaded_face.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace layout {

// A glyph of a text run: its x from the run's left and its y offset from the baseline, in px (fractional, as Skia and
// Ladybird keep them to draw at subpixel positions).
struct PlacedGlyph {
    std::uint16_t glyph = 0;
    float x = 0;
    float y = 0;
};

// The text a text run draws: its face and size, its baseline from the run's top, its characters (the context's
// collapsed text) and their glyphs.
struct TextRun {
    const text::LoadedFace* face = nullptr;
    float pixelSize = 0;
    LayoutUnit baseline = {};
    std::u16string characters = {};
    std::vector<PlacedGlyph> glyphs = {};
};

// Layout's output for one box, or one line's run of a text box's text (docs/research/FIRST_LAYOUT.md): its border box
// (a run's: as wide as its glyphs, as tall as its line), placed relative to its containing block's fragment, and its
// children's fragments. Made whole by layout and never changed after, with no link up, as Chromium's fragments: paint
// and hit testing read only these.
struct Fragment {
    const Box* box = nullptr;
    LayoutUnit x = {};
    LayoutUnit y = {};
    LayoutUnit width = {};
    LayoutUnit height = {};
    std::vector<Fragment> children = {};
    // A text run's; nothing for a box.
    std::optional<TextRun> text = {};
};

} // namespace layout
