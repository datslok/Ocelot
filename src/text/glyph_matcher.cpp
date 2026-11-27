#include "text/glyph_matcher.h"

namespace text {

namespace {

constexpr char32_t zeroWidthNonJoiner = 0x200C;

} // namespace

// ZWNJ is passed over in the context alone (ignore_zwnj: context_match and auto_zwnj), so it still stops ligatures.
bool GlyphMatcher::passesOver(const ShapingGlyph& glyph) const {
    if (!glyph.defaultIgnorable || glyph.hidden) {
        return false;
    }
    return matching == Matching::Context || glyph.codePoint != zeroWidthNonJoiner;
}

bool ComponentCheck::allows(const ShapingGlyph& glyph, std::span<const ShapingGlyph> written,
                            const GlyphMatcher& matcher) {
    const std::uint8_t id = ligatureId(glyph);
    const std::uint8_t component = ligatureComponent(glyph);
    if (firstId == 0 || firstComponent == 0) {
        return id == 0 || component == 0 || id == firstId;
    }
    if (id == firstId && component == firstComponent) {
        return true;
    }
    if (base == Base::NotChecked) {
        base = ligatureSkipped(written, matcher) ? Base::MaySkip : Base::MayNotSkip;
    }
    return base == Base::MaySkip;
}

bool ComponentCheck::ligatureSkipped(std::span<const ShapingGlyph> written, const GlyphMatcher& matcher) const {
    for (auto glyph = written.rbegin(); glyph != written.rend() && ligatureId(*glyph) == firstId; ++glyph) {
        if (ligatureComponent(*glyph) == 0) {
            return matcher.skips(*glyph);
        }
    }
    return false;
}

} // namespace text
