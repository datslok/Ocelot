#include "opened_font.h"
#include "test.h"

#include "text/paragraph.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Lines filled on Ahem, every glyph a square em wide (space included), so at 10 px a character is 10 px and 1000
// units: a width of 50 px holds five.

namespace {

struct FilledText {
    std::u16string text;
    std::int64_t width = 0;

    bool operator==(const FilledText&) const = default;
};

class AhemParagraph {
public:
    explicit AhemParagraph(std::u16string text)
        : ahem(test::ahem), shaper(ahem.latinShaper()), paragraph(std::move(text), shaper, ahem.unitsPerEm()) {}

    std::vector<text::ParagraphLine> lines(float width, float pixelSize = 10) const {
        std::vector<text::ParagraphLine> out;
        paragraph.fill(width, pixelSize, out);
        return out;
    }

    // Filled into a vector that already holds lines, as a window refilling on resize does.
    std::vector<text::ParagraphLine> linesInto(std::vector<text::ParagraphLine>& out, float width,
                                               float pixelSize = 10) const {
        paragraph.fill(width, pixelSize, out);
        return out;
    }

    // Each line's text, hanging spaces included, and its width.
    std::vector<FilledText> texts(float width, float pixelSize = 10) const {
        std::vector<FilledText> out;
        const auto text = paragraph.text();
        for (const text::ParagraphLine& line : lines(width, pixelSize)) {
            out.push_back(
                {.text = std::u16string(text.begin() + line.start, text.begin() + line.end), .width = line.width});
        }
        return out;
    }

    const text::Paragraph& filled() const {
        return paragraph;
    }

private:
    test::OpenedFont ahem;
    text::Shaper shaper;
    text::Paragraph paragraph;
};

using Texts = std::vector<FilledText>;

bool fillThrows(const AhemParagraph& paragraph, float pixelSize) {
    try {
        paragraph.lines(50, pixelSize);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

TEST(paragraphFillsGreedily) {
    const AhemParagraph paragraph(u"AA BB CC");
    CHECK(paragraph.texts(50) == (Texts{{u"AA BB ", 5000}, {u"CC", 2000}}));
}

// "AA BB" is 5000 units: it fits 50 px exactly and not a hundredth of a pixel less.
TEST(paragraphFitIsExact) {
    const AhemParagraph paragraph(u"AA BB CC");
    CHECK(paragraph.texts(50)[0] == (FilledText{u"AA BB ", 5000}));
    CHECK(paragraph.texts(49.99f) == (Texts{{u"AA ", 2000}, {u"BB ", 2000}, {u"CC", 2000}}));
}

// Spaces at a line's end hang: out of its fit and its width, however many.
TEST(paragraphTrailingSpacesHang) {
    const AhemParagraph paragraph(u"AA    BB");
    CHECK(paragraph.texts(20) == (Texts{{u"AA    ", 2000}, {u"BB", 2000}}));
}

// A newline ends its line whatever fits, and hangs like a space; two make an empty line.
TEST(paragraphNewlineEndsLine) {
    const AhemParagraph paragraph(u"AA\nBB\n\nC");
    CHECK(paragraph.texts(100) == (Texts{{u"AA\n", 2000}, {u"BB\n", 2000}, {u"\n", 0}, {u"C", 1000}}));
}

// A tab hangs as a space; CR LF is one break, and U+2028 one of its own, each hanging.
TEST(paragraphBreakCharactersHang) {
    const AhemParagraph paragraph(u"A\tB\r\nC\u2028D");
    CHECK(paragraph.texts(10) == (Texts{{u"A\t", 1000}, {u"B\r\n", 1000}, {u"C\u2028", 1000}, {u"D", 1000}}));
}

TEST(paragraphOverlongWordOnItsOwnLine) {
    const AhemParagraph paragraph(u"A AAAAAA BB");
    CHECK(paragraph.texts(30) == (Texts{{u"A ", 1000}, {u"AAAAAA ", 6000}, {u"BB", 2000}}));
}

TEST(paragraphZeroWidthOneWordALine) {
    const AhemParagraph paragraph(u"AA BB");
    CHECK(paragraph.texts(0) == (Texts{{u"AA ", 2000}, {u"BB", 2000}}));
}

TEST(paragraphEmptyHasNoLines) {
    const AhemParagraph paragraph(u"");
    CHECK(paragraph.lines(50).empty());
}

// Each line's glyphs, its hanging space after contentGlyphEnd.
TEST(paragraphLineGlyphs) {
    const AhemParagraph paragraph(u"AA BB CC");
    const auto lines = paragraph.lines(50);
    REQUIRE(lines.size() == 2u);
    CHECK(lines[0] == (text::ParagraphLine{
                          .start = 0, .end = 6, .glyphStart = 0, .contentGlyphEnd = 5, .glyphEnd = 6, .width = 5000}));
    CHECK(lines[1] == (text::ParagraphLine{
                          .start = 6, .end = 8, .glyphStart = 6, .contentGlyphEnd = 8, .glyphEnd = 8, .width = 2000}));
    CHECK_EQUAL(paragraph.filled().glyphs().size(), 8u);
}

// A refill at any width or size gives what a fresh fill would; the width in ems is what counts.
TEST(paragraphRefillsAsFresh) {
    const AhemParagraph paragraph(u"AA BB CC DD EE");
    const auto wide = AhemParagraph(u"AA BB CC DD EE").lines(80);
    const auto narrow = AhemParagraph(u"AA BB CC DD EE").lines(20);
    std::vector<text::ParagraphLine> reused;
    CHECK(paragraph.linesInto(reused, 80) == wide);
    CHECK(paragraph.linesInto(reused, 20) == narrow);
    CHECK(paragraph.linesInto(reused, 80) == wide);
    CHECK(paragraph.linesInto(reused, 160, 20) == wide);
    CHECK(wide != narrow);
}

TEST(paragraphSizeMustBePositive) {
    const AhemParagraph paragraph(u"AA");
    CHECK(fillThrows(paragraph, 0));
    CHECK(fillThrows(paragraph, -1));
}
