#include "font_builder.h"
#include "font_dump.h"
#include "glyph_paths.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/glyph_data.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

// Glyphs: every glyph of the test fonts against fontTools' dumps (metrics, flattened size, path); then each coordinate
// encoding, each composite placement and transform, each limit and each refusal, on glyphs written by hand.

namespace {

// A font of these glyphs, opened, with its glyph data; the glyph data views the bytes kept here.
class GlyphFont {
public:
    explicit GlyphFont(const std::vector<test::FontTable>& tables) : bytes(test::fontFile(tables)) {}
    GlyphFont(const GlyphFont&) = delete;
    GlyphFont& operator=(const GlyphFont&) = delete;

    std::expected<text::GlyphData, text::FontError> glyphData() const {
        const auto font = text::openFont(base::ByteView(bytes));
        if (!font) {
            throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
        }
        return text::GlyphData::read(*font);
    }

    // The glyph as its path, or the name of the error it was refused with.
    std::string glyph(std::uint16_t glyph) const {
        const auto data = glyphData();
        if (!data) {
            return std::string("glyph data refused: ") + std::string(text::nameOf(data.error()));
        }
        text::GlyphOutline outline;
        const auto read = data->outline(glyph, outline);
        return read ? test::pathText(outline) : std::string(text::nameOf(read.error()));
    }

private:
    std::vector<std::uint8_t> bytes;
};

std::string glyphOf(const std::vector<std::vector<std::uint8_t>>& glyphs, std::uint16_t glyph) {
    return GlyphFont(test::fontWithGlyphs(glyphs)).glyph(glyph);
}

const std::vector<std::uint8_t> square = test::simpleGlyph({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}});
const std::vector<std::uint8_t> empty;

// Every glyph: metrics, contours, points and path against the dump; one check of the count and the first wrong glyph.
void checkEveryGlyph(const test::TestFont& testFont) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(testFont);
    const test::FontDump dump = test::readFontDump(testFont);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto data = text::GlyphData::read(*font);
    REQUIRE(data.has_value());
    REQUIRE_EQUAL(dump.glyphs().size(), data->numGlyphs());
    text::GlyphOutline outline;
    int wrong = 0;
    std::string first;
    for (std::uint16_t glyph = 0; glyph < data->numGlyphs(); ++glyph) {
        const test::DumpedGlyph& expected = dump.glyphs()[glyph];
        const text::HorizontalMetrics metrics = data->metrics(glyph);
        const auto read = data->outline(glyph, outline);
        const std::string actualText =
            read ? std::format("advance {} lsb {} contours {} points {} {}", metrics.advanceWidth,
                               metrics.leftSideBearing, outline.contourEnds.size(), outline.points.size(),
                               test::pathText(outline))
                 : std::string(text::nameOf(read.error()));
        const std::string expectedText =
            std::format("advance {} lsb {} contours {} points {} {}", expected.advance, expected.leftSideBearing,
                        expected.contours, expected.points, expected.path);
        if (actualText != expectedText && wrong++ == 0) {
            first = std::format("glyph {}: {} (expected {})", glyph, actualText.substr(0, 200),
                                expectedText.substr(0, 200));
        }
    }
    CHECK_EQUAL(wrong, 0);
    CHECK_EQUAL(first, std::string());
}

} // namespace

TEST(glyphsAhemEveryGlyph) {
    checkEveryGlyph(test::ahem);
}

// 6253 glyphs: composites to four deep, 5524 components placed by matching points, contours starting off-curve.
TEST(glyphsDejaVuSansEveryGlyph) {
    checkEveryGlyph(test::dejaVuSans);
}

// Each delta encoding read back: 0 as "same", a byte with a positive or negative sign, 16 bits either way, in x and
// y; runs of equal flags joined by the repeat flag; off-curve points kept.
TEST(glyphsCoordinateEncodings) {
    const auto glyph = test::simpleGlyph({{
        {0, 0},
        {0, 0},
        {200, -200},
        {-55, 55, false},
        {-55, 55},
        {1000, -1000},
        {-31000, 31000},
        {-31000, 31000, false},
        {-31000, 31000, false},
        {-31000, 31000, false},
    }});
    CHECK_EQUAL(glyphOf({glyph}, 0),
                std::string("M 0 0 L 0 0 L 200 -200 Q -55 55 -55 55 L 1000 -1000 L -31000 31000 ") +
                    "Q -31000 31000 -31000 31000 Q -31000 31000 -31000 31000 " + "Q -31000 31000 0 0 Z");
}

// The points and contour ends themselves, beside the paths: two contours, an instruction block skipped.
TEST(glyphsPointsAndContours) {
    const auto glyph = test::simpleGlyph({{{0, 0}, {10, 0, false}, {10, 10}}, {{20, 20}}}, 7);
    const GlyphFont font(test::fontWithGlyphs({glyph}));
    const auto data = font.glyphData();
    REQUIRE(data.has_value());
    text::GlyphOutline outline;
    REQUIRE(data->outline(0, outline).has_value());
    REQUIRE_EQUAL(outline.points.size(), 4u);
    CHECK_EQUAL(outline.points[1].x, 10.0f);
    CHECK_EQUAL(outline.points[1].y, 0.0f);
    CHECK(!outline.points[1].onCurve);
    CHECK(outline.points[2].onCurve);
    CHECK_EQUAL(outline.points[3].x, 20.0f);
    REQUIRE_EQUAL(outline.contourEnds.size(), 2u);
    CHECK_EQUAL(outline.contourEnds[0], 2u);
    CHECK_EQUAL(outline.contourEnds[1], 3u);
}

// Equal loca offsets: a glyph with no outline (a space); a glyph of zero contours too.
TEST(glyphsEmpty) {
    CHECK_EQUAL(glyphOf({empty, square}, 0), "");
    CHECK_EQUAL(glyphOf({square, test::simpleGlyph({})}, 1), "");
    CHECK_EQUAL(glyphOf({empty, square}, 1), "M 0 0 L 10 0 L 10 10 L 0 10 Z");
}

// Short loca offsets are halved: the same glyphs read from either format.
TEST(glyphsShortLoca) {
    const GlyphFont font(test::fontWithGlyphs({square, empty, square}, 0));
    CHECK_EQUAL(font.glyph(2), "M 0 0 L 10 0 L 10 10 L 0 10 Z");
    CHECK_EQUAL(font.glyph(1), "");
}

// hmtx: each of the first numberOfHMetrics glyphs has its own advance; later ones share the last, with their own
// side bearings.
TEST(glyphsMetrics) {
    const GlyphFont font(test::fontWithGlyphs({square, square, square, square}, 1, 2));
    const auto data = font.glyphData();
    REQUIRE(data.has_value());
    CHECK_EQUAL(data->metrics(0).advanceWidth, 100);
    CHECK_EQUAL(data->metrics(1).advanceWidth, 101);
    CHECK_EQUAL(data->metrics(2).advanceWidth, 101);
    CHECK_EQUAL(data->metrics(3).advanceWidth, 101);
    CHECK_EQUAL(data->metrics(0).leftSideBearing, 0);
    CHECK_EQUAL(data->metrics(3).leftSideBearing, 3);
}

// A glyph past numGlyphs is the caller's bug.
// loca and hmtx have room past the last glyph here, so it is our check that throws, not a read past their ends.
TEST(glyphsPastNumGlyphsThrow) {
    const auto squareSize = static_cast<std::uint32_t>(square.size());
    auto tables = test::withTable(test::fontWithGlyphs({square}), test::locaTable({0, squareSize, squareSize}, 1));
    tables = test::withTable(tables, {.tag = "hmtx", .bytes = std::vector<std::uint8_t>(12, 0)});
    const GlyphFont font(tables);
    const auto data = font.glyphData();
    REQUIRE(data.has_value());
    text::GlyphOutline outline;
    bool outlineThrew = false;
    bool metricsThrew = false;
    try {
        (void)data->outline(1, outline);
    } catch (const std::out_of_range&) {
        outlineThrew = true;
    }
    try {
        (void)data->metrics(1);
    } catch (const std::out_of_range&) {
        metricsThrew = true;
    }
    CHECK(outlineThrew);
    CHECK(metricsThrew);
}

// Components moved by x, y offsets, in bytes and in 16 bits, negative too; one after the other.
TEST(glyphsCompositeOffsets) {
    const auto composite = test::compositeGlyph({
        {.glyph = 0, .argument1 = -5, .argument2 = 7},
        {.glyph = 0, .argument1 = 1000, .argument2 = -1000},
        {.glyph = 0, .argument1 = 1, .argument2 = 2, .forceWords = true},
    });
    CHECK_EQUAL(glyphOf({square, composite}, 1), std::string("M -5 7 L 5 7 L 5 17 L -5 17 Z ") +
                                                     "M 1000 -1000 L 1010 -1000 L 1010 -990 L 1000 -990 Z " +
                                                     "M 1 2 L 11 2 L 11 12 L 1 12 Z");
}

// Point matching: the component moved so its point lands on the composite's point so far, numbered from the
// composite's own first point; in bytes and 16 bits.
TEST(glyphsCompositeMatchPoints) {
    const auto composite = test::compositeGlyph({
        {.glyph = 0, .argument1 = 100, .argument2 = 0},
        {.glyph = 0, .argument1 = 2, .argument2 = 0, .matchPoints = true},
        {.glyph = 0, .argument1 = 6, .argument2 = 3, .matchPoints = true, .forceWords = true},
    });
    CHECK_EQUAL(glyphOf({square, composite}, 1), std::string("M 100 0 L 110 0 L 110 10 L 100 10 Z ") +
                                                     "M 110 10 L 120 10 L 120 20 L 110 20 Z " +
                                                     "M 120 10 L 130 10 L 130 20 L 120 20 Z");
}

// Nested composites: offsets add up; a nested composite numbers its points from its own first.
TEST(glyphsCompositeNested) {
    const auto inner = test::compositeGlyph({
        {.glyph = 0, .argument1 = 0, .argument2 = 0},
        {.glyph = 0, .argument1 = 2, .argument2 = 0, .matchPoints = true},
    });
    const auto outer = test::compositeGlyph({
        {.glyph = 0, .argument1 = 50, .argument2 = 0},
        {.glyph = 1, .argument1 = 100, .argument2 = 100},
    });
    CHECK_EQUAL(glyphOf({square, inner, outer}, 2), std::string("M 50 0 L 60 0 L 60 10 L 50 10 Z ") +
                                                        "M 100 100 L 110 100 L 110 110 L 100 110 Z " +
                                                        "M 110 110 L 120 110 L 120 120 L 110 120 Z");
}

// The three transforms, x' = xscale x + scale10 y and y' = scale01 x + yscale y; offsets unscaled unless
// SCALED_COMPONENT_OFFSET, as fontTools and Microsoft do. F2DOT14 holds -2 to just under 2, so no scale of 2.
TEST(glyphsCompositeTransforms) {
    const auto composite = test::compositeGlyph({
        {.glyph = 0, .argument1 = 0, .argument2 = 0, .scale = 0.5},
        {.glyph = 0, .argument1 = 100, .argument2 = 0, .xyScale = std::array<double, 2>{1.5, -1}},
        {.glyph = 0, .argument1 = 0, .argument2 = 100, .twoByTwo = std::array<double, 4>{0, 1, -1, 0}},
        {.glyph = 0, .argument1 = 10, .argument2 = 0, .scale = 1.5, .scaledComponentOffset = true},
    });
    CHECK_EQUAL(glyphOf({square, composite}, 1),
                std::string("M 0 0 L 5 0 L 5 5 L 0 5 Z ") + "M 100 0 L 115 0 L 115 -10 L 100 -10 Z " +
                    "M 0 100 L 0 110 L -10 110 L -10 100 Z " + "M 15 0 L 30 0 L 30 15 L 15 15 Z");
}

// Point matching after the transform, as fontTools does: the component's point is matched where the transform
// put it.
TEST(glyphsCompositeMatchAfterTransform) {
    const auto composite = test::compositeGlyph({
        {.glyph = 0, .argument1 = 0, .argument2 = 0},
        {.glyph = 0, .argument1 = 2, .argument2 = 1, .matchPoints = true, .scale = 1.5},
    });
    CHECK_EQUAL(glyphOf({square, composite}, 1), "M 0 0 L 10 0 L 10 10 L 0 10 Z M -5 10 L 10 10 L 10 25 L -5 25 Z");
}

// Nesting to 64 deep reads, 65 does not, as each level is a component; a glyph naming itself, or two naming each
// other, nests without end.
TEST(glyphsDepthLimit) {
    const auto chain = [](std::uint16_t composites) {
        std::vector<std::vector<std::uint8_t>> glyphs;
        for (std::uint16_t glyph = 0; glyph < composites; ++glyph) {
            glyphs.push_back(test::compositeGlyph({{.glyph = static_cast<std::uint16_t>(glyph + 1)}}));
        }
        glyphs.push_back(square);
        return glyphOf(glyphs, 0);
    };
    CHECK_EQUAL(chain(64), "M 0 0 L 10 0 L 10 10 L 0 10 Z");
    CHECK_EQUAL(chain(65), "GlyphTooComplex");
    CHECK_EQUAL(glyphOf({square, test::compositeGlyph({{.glyph = 1}})}, 1), "GlyphTooComplex");
    CHECK_EQUAL(glyphOf({test::compositeGlyph({{.glyph = 1}}), test::compositeGlyph({{.glyph = 0}})}, 0),
                "GlyphTooComplex");
}

// 64 components in all, nested ones counted, read; 65 do not: 8 composites of 8 squares make 72.
TEST(glyphsComponentLimit) {
    const auto squares = [](std::size_t count) {
        return test::compositeGlyph(std::vector<test::Component>(count, test::Component{.glyph = 0}));
    };
    CHECK(glyphOf({square, squares(64)}, 1) != "GlyphTooComplex");
    CHECK_EQUAL(glyphOf({square, squares(65)}, 1), "GlyphTooComplex");
    const auto eightOfEight = test::compositeGlyph(std::vector<test::Component>(8, test::Component{.glyph = 1}));
    CHECK_EQUAL(glyphOf({square, squares(8), eightOfEight}, 2), "GlyphTooComplex");
    const auto sevenOfEight = test::compositeGlyph(std::vector<test::Component>(7, test::Component{.glyph = 1}));
    CHECK(glyphOf({square, squares(8), sevenOfEight}, 2) != "GlyphTooComplex");
}

// 65535 points in all read, 65536 do not, in one simple glyph or flattened from components.
TEST(glyphsPointLimit) {
    const auto pointsGlyph = [](std::size_t count) {
        return test::simpleGlyph({std::vector<test::GlyphPoint>(count, test::GlyphPoint{})});
    };
    const GlyphFont font(
        test::fontWithGlyphs({pointsGlyph(65535), test::compositeGlyph({{.glyph = 0}, {.glyph = 2}}), pointsGlyph(1)}));
    const auto data = font.glyphData();
    REQUIRE(data.has_value());
    text::GlyphOutline outline;
    CHECK(data->outline(0, outline).has_value());
    CHECK_EQUAL(outline.points.size(), 65535u);
    CHECK_EQUAL(text::nameOf(data->outline(1, outline).error()), "GlyphTooComplex");
    CHECK(outline.points.empty());
    // The largest endPtsOfContours, 0xFFFF, is 65536 points.
    std::vector<std::uint8_t> tooMany = pointsGlyph(1);
    tooMany[10] = 0xFF;
    tooMany[11] = 0xFF;
    CHECK_EQUAL(glyphOf({tooMany}, 0), "GlyphTooComplex");
}

// A glyph whose bytes break a rule is refused alone, and the outline is left empty.
TEST(glyphsBrokenSimple) {
    // Shorter than the 10-byte header.
    CHECK_EQUAL(glyphOf({{0, 1, 0, 0}}, 0), "BadGlyph");
    // Contour ends not increasing: one before the last, or equal to it, a contour of no points. Four points of four
    // different flags, so no repeat overruns the fewer points the broken ends claim and refuses the glyph first.
    std::vector<std::uint8_t> ends = test::simpleGlyph({{{0, 0}, {1, 1}}, {{300, 2}, {3, -3}}});
    ends[13] = 0;
    CHECK_EQUAL(glyphOf({ends}, 0), "BadGlyph");
    ends[13] = 1;
    CHECK_EQUAL(glyphOf({ends}, 0), "BadGlyph");
    // Instructions past the end.
    std::vector<std::uint8_t> instructions = test::simpleGlyph({{{0, 0}}});
    instructions[12] = 0x10;
    CHECK_EQUAL(glyphOf({instructions}, 0), "BadGlyph");
    // A repeat count past the points: three points, each the same, one flag repeated 2, made 3.
    std::vector<std::uint8_t> repeat = test::simpleGlyph({{{0, 0}, {0, 0}, {0, 0}}});
    repeat[15] = 3;
    CHECK_EQUAL(glyphOf({repeat}, 0), "BadGlyph");
    // Flags or coordinates cut off.
    std::vector<std::uint8_t> cut = test::simpleGlyph({{{0, 0}, {1000, 1000}}});
    for (std::size_t size = 10; size < cut.size(); ++size) {
        const std::vector<std::uint8_t> shorter(cut.begin(), cut.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK_EQUAL(std::format("{} bytes: {}", size, glyphOf({shorter}, 0)), std::format("{} bytes: BadGlyph", size));
    }
    CHECK_EQUAL(glyphOf({cut}, 0), "M 0 0 L 1000 1000 Z");
}

TEST(glyphsBrokenComposite) {
    // A component past numGlyphs.
    CHECK_EQUAL(glyphOf({square, test::compositeGlyph({{.glyph = 2}})}, 1), "BadGlyph");
    // Matched points past the composite's points so far, or past the component's.
    CHECK_EQUAL(
        glyphOf({square, test::compositeGlyph({{.glyph = 0, .argument1 = 0, .argument2 = 0, .matchPoints = true}})}, 1),
        "BadGlyph");
    CHECK_EQUAL(
        glyphOf({square, test::compositeGlyph(
                             {{.glyph = 0}, {.glyph = 0, .argument1 = 4, .argument2 = 0, .matchPoints = true}})},
                1),
        "BadGlyph");
    CHECK_EQUAL(
        glyphOf({square, test::compositeGlyph(
                             {{.glyph = 0}, {.glyph = 0, .argument1 = 0, .argument2 = 4, .matchPoints = true}})},
                1),
        "BadGlyph");
    // Cut off anywhere inside a component, its arguments or its transform.
    const auto whole = test::compositeGlyph(
        {{.glyph = 0, .argument1 = 300, .argument2 = 0, .twoByTwo = std::array<double, 4>{1, 0, 0, 1}}});
    for (std::size_t size = 10; size < whole.size(); ++size) {
        const std::vector<std::uint8_t> shorter(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK_EQUAL(std::format("{} bytes: {}", size, glyphOf({square, shorter}, 1)),
                    std::format("{} bytes: BadGlyph", size));
    }
    CHECK_EQUAL(glyphOf({square, whole}, 1), "M 300 0 L 310 0 L 310 10 L 300 10 Z");
}

// loca's own offsets: one glyph's end before its start, or past glyf, refuses that glyph only.
TEST(glyphsBrokenLoca) {
    auto tables = test::fontWithGlyphs({square, square});
    const auto squareSize = static_cast<std::uint32_t>(square.size());
    const GlyphFont backwards(test::withTable(tables, test::locaTable({0, squareSize, 4, 2 * squareSize}, 1)));
    CHECK_EQUAL(backwards.glyph(0), "M 0 0 L 10 0 L 10 10 L 0 10 Z");
    CHECK_EQUAL(backwards.glyph(1), "BadGlyph");
    const GlyphFont past(test::withTable(tables, test::locaTable({0, squareSize, 3 * squareSize}, 1)));
    CHECK_EQUAL(past.glyph(0), "M 0 0 L 10 0 L 10 10 L 0 10 Z");
    CHECK_EQUAL(past.glyph(1), "BadGlyph");
}

// The tables: missing, or shorter than numGlyphs and numberOfHMetrics ask.
TEST(glyphsBrokenTables) {
    const auto tables = test::fontWithGlyphs({square, square});
    for (const char* tag : {"glyf", "loca", "hmtx"}) {
        CHECK_EQUAL(text::nameOf(GlyphFont(test::withoutTable(tables, tag)).glyphData().error()), "MissingTable");
    }
    // Three loca offsets for two glyphs; two are too few.
    CHECK_EQUAL(text::nameOf(GlyphFont(test::withTable(tables, test::locaTable({0, 4}, 1))).glyphData().error()),
                "BadLoca");
    // Two advances and two bearings for two glyphs, 8 bytes; 7 are too few.
    const std::vector<std::uint8_t> shortHmtx(7, 0);
    CHECK_EQUAL(
        text::nameOf(GlyphFont(test::withTable(tables, {.tag = "hmtx", .bytes = shortHmtx})).glyphData().error()),
        "BadHmtx");
    // One advance and bearing, then one bearing alone, 6 bytes: 4, room for the advance only, are too few.
    const auto oneMetric = test::fontWithGlyphs({square, square}, 1, 1);
    const std::vector<std::uint8_t> advanceOnly(4, 0);
    CHECK_EQUAL(
        text::nameOf(GlyphFont(test::withTable(oneMetric, {.tag = "hmtx", .bytes = advanceOnly})).glyphData().error()),
        "BadHmtx");
    CHECK(GlyphFont(oneMetric).glyphData().has_value());
}

// Whatever the bytes, reading a glyph answers and never throws (rule 9): Ahem's simple glyphs and DejaVu Sans's
// composites, each of 4000 times with one byte of the glyph changed, by a fixed sequence.
TEST(glyphsNeverThrow) {
    for (const test::TestFont* testFont : {&test::ahem, &test::dejaVuSans}) {
        const std::vector<std::uint8_t> original = test::readFontBytes(*testFont);
        const auto font = text::openFont(base::ByteView(original));
        REQUIRE(font.has_value());
        const auto loca = font->directory.find(text::tagOf("loca"));
        const auto glyfRecord =
            std::ranges::find(font->directory.records, text::tagOf("glyf"), &text::TableRecord::tag);
        REQUIRE(loca.has_value());
        const bool longOffsets = font->head.indexToLocFormat == 1;
        const auto offsetOf = [&](std::uint32_t glyph) -> std::uint32_t {
            return longOffsets ? loca->u32(4 * glyph) : 2u * loca->u16(2 * glyph);
        };
        // Glyphs with outlines: composites in DejaVu Sans, as Ahem has none.
        std::vector<std::uint16_t> glyphs;
        for (std::uint16_t glyph = 0; glyph < font->maxp.numGlyphs; ++glyph) {
            const std::uint32_t start = offsetOf(glyph);
            if (offsetOf(glyph + 1u) <= start + 10) {
                continue;
            }
            const auto contours = static_cast<std::int16_t>(original[glyfRecord->offset + start] << 8 |
                                                            original[glyfRecord->offset + start + 1]);
            if (testFont == &test::ahem || contours < 0) {
                glyphs.push_back(glyph);
            }
        }
        REQUIRE(!glyphs.empty());
        std::uint32_t state = 777;
        auto next = [&] {
            state = state * 1103515245u + 12345u;
            return state >> 8;
        };
        text::GlyphOutline outline;
        for (int trial = 0; trial < 4000; ++trial) {
            const std::uint16_t glyph = glyphs[next() % glyphs.size()];
            const std::uint32_t start = offsetOf(glyph);
            std::vector<std::uint8_t> changed = original;
            changed[glyfRecord->offset + start + next() % (offsetOf(glyph + 1u) - start)] =
                static_cast<std::uint8_t>(next());
            const auto changedFont = text::openFont(base::ByteView(changed));
            REQUIRE(changedFont.has_value());
            const auto data = text::GlyphData::read(*changedFont);
            REQUIRE(data.has_value());
            const auto read = data->outline(glyph, outline);
            CHECK(read.has_value() || outline.points.empty());
        }
    }
}
