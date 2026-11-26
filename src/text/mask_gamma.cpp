#include "text/mask_gamma.h"

#include "base/srgb.h"

#include <cmath>
#include <stdexcept>

namespace text {

namespace {

// Skia keeps gamma in 2.6 fixed point (InternalGammaFromExternal, truncated) and contrast in 1/255
// (InternalContrastFromExternal, rounded); the tables are built from the values those give back.
constexpr float gammaSteps = 64.0f;
constexpr float contrastSteps = 255.0f;

// SkColorSpaceLuminance: gamma 0 is the sRGB curve, otherwise a power.
float toLinear(float gamma, float value) {
    return gamma == 0 ? base::srgbToLinear(value) : std::pow(value, gamma);
}

float fromLinear(float gamma, float value) {
    return gamma == 0 ? base::linearToSrgb(value) : std::pow(value, 1.0f / gamma);
}

// sk_t_scale255: a table's index in luminanceBits, its bits repeated to fill a byte (1 is 36, 7 is 255).
float luminanceOfTable(int index) {
    const int bits = index << (8 - luminanceBits) | index << (8 - 2 * luminanceBits) | index >> (3 * luminanceBits - 8);
    return static_cast<float>(bits) / 255.0f;
}

// apply_contrast: coverage pushed up, most in the middle.
float withContrast(float coverage, float contrast) {
    return coverage + (1.0f - coverage) * contrast * coverage;
}

// sk_float_round2int then SkToU8. Skia only asserts the range; mixed values stay within it, so the clamp is for safety.
std::uint8_t toByte(float value) {
    const float rounded = std::floor(255.0f * value + 0.5f);
    return static_cast<std::uint8_t>(rounded < 0 ? 0 : rounded > 255 ? 255 : rounded);
}

/*
 * SkTMaskGamma_build_correcting_lut, in its order: the background guessed as the text's opposite, the mix worked out in
 * linear light, then the coverage that a plain mix of the encoded bytes would need to look the same. Skia applies only
 * the contrast when text and guess are within 1/256 of each other; no table's luminance comes that close to 0.5
 * (the nearest are 0.43 and 0.57), so that case is left out.
 */
GammaTable correctingTable(float textLuminance, float gamma, float contrast) {
    const float text = textLuminance;
    const float linearText = toLinear(gamma, text);
    const float background = 1.0f - text;
    const float linearBackground = toLinear(gamma, background);
    // The contrast tapers off to 0 as the text nears white.
    const float adjustedContrast = contrast * linearBackground;
    GammaTable table;
    for (int i = 0; i < 256; ++i) {
        const float coverage = withContrast(static_cast<float>(i) / 255.0f, adjustedContrast);
        const float linearOut = linearText * coverage + (1.0f - coverage) * linearBackground;
        const float out = fromLinear(gamma, linearOut);
        table[i] = toByte((out - background) / (text - background));
    }
    return table;
}

} // namespace

std::uint8_t luminanceOf(base::Pixel color) {
    const std::uint32_t red = color >> 16 & 0xFF;
    const std::uint32_t green = color >> 8 & 0xFF;
    const std::uint32_t blue = color & 0xFF;
    return static_cast<std::uint8_t>((red * 54 + green * 183 + blue * 19) >> 8);
}

MaskGamma::MaskGamma(double gamma, double contrast) {
    if (!(gamma >= 0 && gamma < 4) || !(contrast >= 0 && contrast <= 1)) {
        throw std::invalid_argument("mask gamma outside [0, 4) or contrast outside [0, 1]");
    }
    const auto gammaStep = static_cast<std::uint8_t>(static_cast<float>(gamma) * gammaSteps);
    const auto contrastStep = static_cast<std::uint8_t>(static_cast<float>(contrast) * contrastSteps + 0.5f);
    // Skia skips the tables for gamma 1 without contrast (CachedMaskGamma); built anyway, they come out unchanged
    // coverage (tested), so no case of our own.
    for (int index = 0; index < gammaTableCount; ++index) {
        tables[index] = correctingTable(luminanceOfTable(index), gammaStep / gammaSteps, contrastStep / contrastSteps);
    }
}

} // namespace text
