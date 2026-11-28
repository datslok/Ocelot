#include "text/paragraph.h"

#include "unicode/line_breaker.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

// Collapsible spaces hang at a line's end (CSS Text 3 §4.1.3, https://www.w3.org/TR/css-text-3/#white-space-phase-2),
// and so do the characters a mandatory break comes after (UAX #14's BK, CR, LF and NL), which are never drawn.
bool hangsAtLineEnd(char16_t character) {
    switch (character) {
    case u'\t':
    case u'\n':
    case u'\v':
    case u'\f':
    case u'\r':
    case u' ':
    case 0x0085:
    case 0x2028:
    case 0x2029:
        return true;
    default:
        return false;
    }
}

// Text positions and glyph indices are 32 bits; the shaper refuses runs of 2^32 code units, which leaves room for
// the glyphs a run's characters can become.
constexpr std::size_t maxTextLength = std::numeric_limits<std::int32_t>::max();

} // namespace

Paragraph::Paragraph(std::u16string text, Shaper& shaper, std::uint16_t unitsPerEm)
    : paragraphText(std::move(text)), unitsPerEm(unitsPerEm) {
    if (paragraphText.size() > maxTextLength) {
        throw std::length_error("a paragraph's text is longer than 2^31 code units");
    }
    shaper.shape(paragraphText, shapedGlyphs);
    unicode::LineBreaker breaker(paragraphText);
    while (const auto opportunity = breaker.next()) {
        breaks.push_back(
            {.position = static_cast<std::uint32_t>(opportunity->position), .mandatory = opportunity->mandatory});
    }
    breaks.shrink_to_fit();
}

// Greedy filling, as every engine does for `text-wrap: wrap`: the last break that fits ends the line. One walk over
// the glyphs and breaks, advances summed in font units, so a refill costs what the text is, never a reshape.
void Paragraph::fill(float width, float pixelSize, std::vector<ParagraphLine>& out) const {
    // Written so NaN fails too.
    if (!(pixelSize > 0)) {
        throw std::invalid_argument("a paragraph's font size must be above 0");
    }
    out.clear();
    const double available = static_cast<double>(width) * unitsPerEm / pixelSize;

    // A line's end and the advances before it, from which the next line starts.
    struct LineEnd {
        ParagraphLine line;
        std::int64_t advancesBefore = 0;
    };
    ParagraphLine current{};
    std::int64_t lineStartAdvances = 0;
    std::int64_t advances = 0;
    // Up to the last glyph that does not hang.
    std::int64_t contentAdvances = 0;
    std::uint32_t contentGlyphs = 0;
    std::uint32_t glyph = 0;
    std::optional<LineEnd> lastFit;

    const auto endingAt = [&](std::uint32_t position) {
        const bool hasContent = contentGlyphs > current.glyphStart;
        ParagraphLine line = current;
        line.end = position;
        line.contentGlyphEnd = hasContent ? contentGlyphs : current.glyphStart;
        line.glyphEnd = glyph;
        line.width = hasContent ? contentAdvances - lineStartAdvances : 0;
        return LineEnd{.line = line, .advancesBefore = advances};
    };
    const auto fits = [&](const LineEnd& end) { return static_cast<double>(end.line.width) <= available; };
    const auto take = [&](const LineEnd& end) {
        out.push_back(end.line);
        current = {.start = end.line.end, .glyphStart = end.line.glyphEnd};
        lineStartAdvances = end.advancesBefore;
    };

    for (const Break& at : breaks) {
        while (glyph < shapedGlyphs.size() && shapedGlyphs[glyph].cluster < at.position) {
            const ShapedGlyph& shaped = shapedGlyphs[glyph];
            advances += shaped.xAdvance;
            ++glyph;
            if (!hangsAtLineEnd(paragraphText[shaped.cluster])) {
                contentAdvances = advances;
                contentGlyphs = glyph;
            }
        }
        LineEnd end = endingAt(at.position);
        if (!fits(end) && lastFit) {
            take(*lastFit);
            lastFit.reset();
            end = endingAt(at.position);
        }
        if (fits(end) && !at.mandatory) {
            lastFit = end;
            continue;
        }
        // Mandatory, or a word wider than the line alone on it. The text's end is always mandatory (LB3), so no fit
        // is left after the loop.
        take(end);
    }
}

} // namespace text
