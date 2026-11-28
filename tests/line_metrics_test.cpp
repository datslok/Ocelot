#include "file_names.h"
#include "font_builder.h"
#include "opened_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/font.h"
#include "text/line_metrics.h"

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// Line metrics by DirectWrite's rule (Wine's opentype_get_font_metrics) and Blink's rounding
// (docs/research/PARAGRAPH.md). The builder's hhea is 810 / -190, gap 33; its OS/2 typo 780 / -220, gap 44, win
// 900 / 300.

namespace {

text::FontLineMetrics metricsOf(const std::vector<test::FontTable>& tables) {
    const auto bytes = test::fontFile(tables);
    return text::fontLineMetrics(text::openFont(base::ByteView(bytes)).value());
}

std::vector<test::FontTable> withOs2(const test::Os2Fields& os2, const test::HheaFields& hhea = {}) {
    return test::withTable(test::withTable(test::minimalFont(), test::hheaTable(hhea)), test::os2Table(os2));
}

// Segoe UI's DirectWrite values (2048 units an em), read from this machine's font.
constexpr text::FontLineMetrics segoeUi{.ascent = 2210, .descent = 514, .lineGap = 0};

} // namespace

// Ahem's every pair is 800 / 200, gap 0: a 16 px line at 16 px, as browsers draw it.
TEST(lineMetricsAhem) {
    const test::OpenedFont ahem(test::ahem);
    const text::FontLineMetrics metrics = text::fontLineMetrics(ahem.font);
    CHECK(metrics == (text::FontLineMetrics{.ascent = 800, .descent = 200, .lineGap = 0}));
    CHECK(text::pixelLineMetrics(metrics, ahem.unitsPerEm(), 16) ==
          (text::PixelLineMetrics{.ascent = 13, .descent = 3, .lineHeight = 16}));
}

// The win values, with whatever hhea's ascender, descender and gap reach beyond them as the gap: 1033 - 1000.
TEST(lineMetricsWinValuesTakeHheasExtraAsGap) {
    const auto metrics = metricsOf(withOs2({.fsSelection = 0, .usWinAscent = 800, .usWinDescent = 200}));
    CHECK(metrics == (text::FontLineMetrics{.ascent = 800, .descent = 200, .lineGap = 33}));
}

// hhea's 1033 is short of the win values' 1200: no gap, never a negative one.
TEST(lineMetricsGapNeverNegative) {
    const auto metrics = metricsOf(withOs2({.fsSelection = 0}));
    CHECK(metrics == (text::FontLineMetrics{.ascent = 900, .descent = 300, .lineGap = 0}));
}

// Some fonts store usWinDescent signed: DirectWrite takes its size. 0xFFF0 is -16, so 16, and a gap of
// 1033 - 916.
TEST(lineMetricsWinDescentReadSigned) {
    const auto metrics = metricsOf(withOs2({.fsSelection = 0, .usWinDescent = 0xFFF0}));
    CHECK(metrics == (text::FontLineMetrics{.ascent = 900, .descent = 16, .lineGap = 117}));
}

// USE_TYPO_METRICS (fsSelection bit 7) asks for the typo values, gap included.
TEST(lineMetricsTypoValuesWhenAsked) {
    const auto metrics = metricsOf(withOs2({.fsSelection = 0x80}));
    CHECK(metrics == (text::FontLineMetrics{.ascent = 780, .descent = 220, .lineGap = 44}));
}

// A typo descender above the baseline is no descent at all.
TEST(lineMetricsTypoDescenderAboveBaselineIsZero) {
    const auto metrics = metricsOf(withOs2({.fsSelection = 0x80, .sTypoDescender = 30}));
    CHECK(metrics == (text::FontLineMetrics{.ascent = 780, .descent = 0, .lineGap = 44}));
}

// No OS/2: hhea's ascender and descender, and no gap even though hhea gives one.
TEST(lineMetricsHheaWithoutOs2) {
    const auto metrics = metricsOf(test::minimalFont());
    CHECK(metrics == (text::FontLineMetrics{.ascent = 810, .descent = 190, .lineGap = 0}));
}

// Segoe UI as Chrome draws it: 21 px lines at 16 px, 17 at 13.333 px, 27 at 20 px.
TEST(lineMetricsSegoeUiPixels) {
    CHECK(text::pixelLineMetrics(segoeUi, 2048, 16) ==
          (text::PixelLineMetrics{.ascent = 17, .descent = 4, .lineHeight = 21}));
    CHECK(text::pixelLineMetrics(segoeUi, 2048, 13.333f) ==
          (text::PixelLineMetrics{.ascent = 14, .descent = 3, .lineHeight = 17}));
    CHECK(text::pixelLineMetrics(segoeUi, 2048, 20) ==
          (text::PixelLineMetrics{.ascent = 22, .descent = 5, .lineHeight = 27}));
}

// Each part rounded alone: Arial's 16 px gap of 0.52 px is a whole pixel of its own, 14 + 3 + 1.
TEST(lineMetricsGapRoundedAlone) {
    const text::FontLineMetrics arial{.ascent = 1854, .descent = 434, .lineGap = 67};
    CHECK(text::pixelLineMetrics(arial, 2048, 16) ==
          (text::PixelLineMetrics{.ascent = 14, .descent = 3, .lineHeight = 18}));
}

// Halves round up for ascent and descent (Skia's floor(x + 0.5)), away from zero for the gap (lroundf): a typo gap
// of -0.5 px takes a pixel off.
TEST(lineMetricsHalvesRoundAsBlink) {
    const text::FontLineMetrics halves{.ascent = 500, .descent = 500, .lineGap = -500};
    CHECK(text::pixelLineMetrics(halves, 1000, 1) ==
          (text::PixelLineMetrics{.ascent = 1, .descent = 1, .lineHeight = 1}));
}

// Every installed face reads as DirectWrite reads it.
TEST(lineMetricsMatchDirectWriteOnSystemFonts) {
    int checked = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto expected = platform::directWriteLineMetrics(face);
        REQUIRE(expected.has_value());
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        ++checked;
        const text::FontLineMetrics ours = text::fontLineMetrics(*font);
        const text::FontLineMetrics theirs{
            .ascent = expected->ascent, .descent = expected->descent, .lineGap = expected->lineGap};
        if (ours != theirs || font->head.unitsPerEm != expected->designUnitsPerEm) {
            wrong.push_back(std::format("{} face {}: ours {} / {} / {} of {}, DirectWrite's {} / {} / {} of {}",
                                        test::lowercaseFileName(face.path), face.faceIndex, ours.ascent, ours.descent,
                                        ours.lineGap, font->head.unitsPerEm, theirs.ascent, theirs.descent,
                                        theirs.lineGap, expected->designUnitsPerEm));
        }
        if (test::lowercaseFileName(face.path) == "segoeui.ttf") {
            CHECK(ours == segoeUi);
        }
    }
    CHECK(checked > 100);
    CHECK_EQUAL(wrong.size(), 0u);
    for (std::size_t index = 0; index < wrong.size() && index < 10; ++index) {
        CHECK_EQUAL(wrong[index], "");
    }
}
