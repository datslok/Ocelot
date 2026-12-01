#pragma once

#include "layout/font_cache.h"

#include <memory>

namespace test {

// Ahem for every face (WPT's test font: every glyph, the space too, a 1 em square, ascent 0.8 em, descent 0.2), so a
// layout test's numbers can be worked out by hand: at 16 px each character is 16 px wide and a line 13 + 3 px.
class AhemFontFiles final : public layout::FontFileSource {
public:
    std::unique_ptr<text::FontFile> open(const layout::FaceKey& key) override;
};

} // namespace test
