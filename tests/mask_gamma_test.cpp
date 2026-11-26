#include "test.h"

#include "base/pixel_buffer.h"
#include "base/srgb.h"
#include "text/mask_gamma.h"

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

// The sRGB curve, the luminance of colours, and Skia's mask gamma tables: values worked out by hand from Skia's
// formula, the defaults, the plain mix, coarse settings, refusals.

namespace {

bool closeTo(float actual, float expected) {
    return std::abs(actual - expected) < 1e-6f;
}

bool maskGammaThrows(double gamma, double contrast) {
    try {
        text::MaskGamma unused(gamma, contrast);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

std::vector<std::uint8_t> entries(const text::GammaTable& table, const std::vector<int>& coverages) {
    std::vector<std::uint8_t> picked;
    for (int coverage : coverages) {
        picked.push_back(table[coverage]);
    }
    return picked;
}

} // namespace

// 0.5 decodes to 0.214041 (the 2.4 power), 0.02 lies on the straight line near black.
TEST(srgbKnownValues) {
    CHECK(closeTo(base::srgbToLinear(0), 0));
    CHECK(closeTo(base::srgbToLinear(1), 1));
    CHECK(closeTo(base::srgbToLinear(0.5f), 0.214041f));
    CHECK(closeTo(base::srgbToLinear(0.02f), 0.02f / 12.92f));
    CHECK(closeTo(base::linearToSrgb(0.214041f), 0.5f));
    CHECK(closeTo(base::linearToSrgb(0.001f), 0.01292f));
}

TEST(srgbEveryByteSurvivesTheRoundTrip) {
    bool same = true;
    for (int byte = 0; byte < 256; ++byte) {
        const float back = base::linearToSrgb(base::srgbToLinear(static_cast<float>(byte) / 255.0f));
        same = same && std::lround(back * 255.0f) == byte;
    }
    CHECK(same);
}

// Skia's weights 54, 183 and 19 of 256.
TEST(luminanceOfColours) {
    CHECK_EQUAL(text::luminanceOf(base::rgb(255, 255, 255)), 255);
    CHECK_EQUAL(text::luminanceOf(base::rgb(0, 0, 0)), 0);
    CHECK_EQUAL(text::luminanceOf(base::rgb(255, 0, 0)), 53);
    CHECK_EQUAL(text::luminanceOf(base::rgb(0, 255, 0)), 182);
    CHECK_EQUAL(text::luminanceOf(base::rgb(0, 0, 255)), 18);
}

// The top 3 bits of the luminance pick the table: #121212's 18 is table 0, #E0E0E0's 224 table 7, mid grey table 4.
TEST(maskGammaPicksTheTableByLuminance) {
    const text::MaskGamma gamma(0, 1);
    CHECK(&gamma.tableFor(base::rgb(0x12, 0x12, 0x12)) == &gamma.table(0));
    CHECK(&gamma.tableFor(base::rgb(0xE0, 0xE0, 0xE0)) == &gamma.table(7));
    CHECK(&gamma.tableFor(base::rgb(0x80, 0x80, 0x80)) == &gamma.table(4));
}

// White text: its guessed background is black, so contrast does nothing and each entry is the coverage encoded as
// sRGB; half coverage 1.055 × (128 / 255)^(1 / 2.4) − 0.055 = 0.7367, 188. Black text, full contrast: 128 / 255
// pushed to 0.7520, then 1 − encode(1 − 0.7520) = 0.4649, 119; without contrast 68.
TEST(maskGammaWorkedByHand) {
    const text::MaskGamma chromeOnWindows(0, 1);
    CHECK_EQUAL(chromeOnWindows.table(7)[128], 188);
    CHECK_EQUAL(chromeOnWindows.table(0)[128], 119);
    const text::MaskGamma noContrast(0, 0);
    CHECK_EQUAL(noContrast.table(7)[128], 188);
    CHECK_EQUAL(noContrast.table(0)[128], 68);
    // A power of 2: white text's entries are the square root, sqrt(64 / 255) = 0.5010, 128.
    const text::MaskGamma squared(2, 0.3);
    CHECK_EQUAL(squared.table(7)[64], 128);
}

// The sRGB curve with full contrast at coverage 0, 32, 64, 128, 192 and 255 in each table, from Skia's formula in
// double (Python): every table keeps 0 and 255, darker text gets bolder in the middle.
TEST(maskGammaChromeOnWindowsTables) {
    const text::MaskGamma gamma(0, 1);
    const std::vector<int> coverages = {0, 32, 64, 128, 192, 255};
    const std::vector<std::vector<std::uint8_t>> expected = {
        {0, 28, 58, 119, 185, 255},  {0, 29, 58, 118, 183, 255},  {0, 30, 61, 124, 189, 255},
        {0, 35, 69, 135, 198, 255},  {0, 43, 81, 149, 207, 255},  {0, 56, 99, 164, 214, 255},
        {0, 77, 119, 177, 220, 255}, {0, 99, 137, 188, 225, 255},
    };
    for (int index = 0; index < text::gammaTableCount; ++index) {
        CHECK_EQUAL(entries(gamma.table(index), coverages), expected[index]);
    }
}

TEST(maskGammaOneWithoutContrastIsAPlainMix) {
    const text::MaskGamma plain(1, 0);
    bool unchanged = true;
    for (int index = 0; index < text::gammaTableCount; ++index) {
        for (int coverage = 0; coverage < 256; ++coverage) {
            unchanged = unchanged && plain.table(index)[coverage] == coverage;
        }
    }
    CHECK(unchanged);
}

// Kept in Skia's steps: gamma 2.2 is 140 / 64 = 2.1875, contrast 0.5 is 128 / 255.
TEST(maskGammaKeepsSkiasSteps) {
    const text::MaskGamma asked(2.2, 0.5);
    const text::MaskGamma kept(2.1875, 128.0 / 255.0);
    bool same = true;
    for (int index = 0; index < text::gammaTableCount; ++index) {
        same = same && asked.table(index) == kept.table(index);
    }
    CHECK(same);
    CHECK(asked.table(0) != text::MaskGamma(2.2, 0.51).table(0));
}

TEST(maskGammaRefusesSettingsOutOfRange) {
    CHECK(maskGammaThrows(-0.1, 0.5));
    CHECK(maskGammaThrows(4, 0.5));
    CHECK(maskGammaThrows(1, 1.01));
    CHECK(maskGammaThrows(std::nan(""), 0.5));
    CHECK(!maskGammaThrows(3.98, 1));
}
