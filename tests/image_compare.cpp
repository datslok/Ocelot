#include "image_compare.h"

#include <algorithm>

namespace test {

namespace {

constexpr base::Pixel yellow = base::rgb(255, 255, 0);
constexpr base::Pixel red = base::rgb(255, 0, 0);

std::uint32_t channelDifference(base::Pixel first, base::Pixel second, int shift) {
    const auto a = static_cast<int>(first >> shift & 0xFF);
    const auto b = static_cast<int>(second >> shift & 0xFF);
    return static_cast<std::uint32_t>(a > b ? a - b : b - a);
}

// The largest difference over a pixel's three channels.
std::uint32_t pixelDifference(base::Pixel first, base::Pixel second) {
    return std::max({channelDifference(first, second, 16), channelDifference(first, second, 8),
                     channelDifference(first, second, 0)});
}

} // namespace

ImageComparison compareImages(const base::PixelBuffer& reference, const base::PixelBuffer& candidate,
                              const ImageTolerance& tolerance) {
    ImageComparison result;
    result.sameSize = reference.width() == candidate.width() && reference.height() == candidate.height();
    if (!result.sameSize) {
        return result;
    }
    result.heatmap = base::PixelBuffer(reference.width(), reference.height());
    for (int y = 0; y < reference.height(); ++y) {
        const auto expected = reference.row(y);
        const auto actual = candidate.row(y);
        for (int x = 0; x < reference.width(); ++x) {
            const std::uint32_t difference = pixelDifference(expected[x], actual[x]);
            if (difference == 0) {
                continue;
            }
            result.largestDifference = std::max(result.largestDifference, difference);
            ++result.differingPixels;
            const bool over = difference > tolerance.maxStepDifference;
            result.pixelsOverTolerance += over ? 1 : 0;
            result.heatmap.fill({.x = x, .y = y, .width = 1, .height = 1}, over ? red : yellow);
        }
    }
    const double pixels = static_cast<double>(reference.width()) * reference.height();
    const double differingShare = pixels > 0 ? static_cast<double>(result.differingPixels) / pixels : 0.0;
    result.passes = result.pixelsOverTolerance == 0 && differingShare <= tolerance.maxDifferingShare;
    return result;
}

} // namespace test
