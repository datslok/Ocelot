#include "image_compare.h"
#include "test.h"

#include "base/pixel_buffer.h"

#include <cstdint>

// Comparing pictures: equal ones pass, a step within the tolerance passes in few pixels and fails in many, a larger
// step fails, sizes must match, and the heatmap marks each kind.

namespace {

base::PixelBuffer grey(int width, int height, std::uint8_t level) {
    base::PixelBuffer picture(width, height);
    picture.fill(picture.bounds(), base::rgb(level, level, level));
    return picture;
}

void setPixel(base::PixelBuffer& picture, int x, int y, base::Pixel color) {
    picture.fill({.x = x, .y = y, .width = 1, .height = 1}, color);
}

} // namespace

TEST(imageCompareEqualPicturesPass) {
    const test::ImageComparison result = test::compareImages(grey(4, 3, 100), grey(4, 3, 100));
    CHECK(result.sameSize);
    CHECK(result.passes);
    CHECK_EQUAL(result.differingPixels, 0u);
    CHECK_EQUAL(result.heatmap.pixel(3, 2), base::rgb(0, 0, 0));
}

// One pixel of 2000 one step off in blue alone is 0.05%: within the 0.1% share; one step in every pixel is not.
TEST(imageCompareOneStepPassesInFewPixelsOnly) {
    base::PixelBuffer candidate = grey(50, 40, 100);
    setPixel(candidate, 7, 3, base::rgb(100, 100, 101));
    const test::ImageComparison few = test::compareImages(grey(50, 40, 100), candidate);
    CHECK(few.passes);
    CHECK_EQUAL(few.largestDifference, 1u);
    CHECK_EQUAL(few.differingPixels, 1u);
    CHECK_EQUAL(few.pixelsOverTolerance, 0u);
    CHECK_EQUAL(few.heatmap.pixel(7, 3), base::rgb(255, 255, 0));
    CHECK_EQUAL(few.heatmap.pixel(8, 3), base::rgb(0, 0, 0));

    const test::ImageComparison all = test::compareImages(grey(50, 40, 100), grey(50, 40, 101));
    CHECK(!all.passes);
    CHECK_EQUAL(all.differingPixels, 2000u);
}

// Two steps in red alone, and darker rather than brighter: over the tolerance, marked red.
TEST(imageCompareALargerStepFails) {
    base::PixelBuffer candidate = grey(4, 3, 100);
    setPixel(candidate, 1, 2, base::rgb(98, 100, 100));
    const test::ImageComparison result = test::compareImages(grey(4, 3, 100), candidate);
    CHECK(!result.passes);
    CHECK_EQUAL(result.largestDifference, 2u);
    CHECK_EQUAL(result.pixelsOverTolerance, 1u);
    CHECK_EQUAL(result.heatmap.pixel(1, 2), base::rgb(255, 0, 0));
}

TEST(imageCompareSizesMustMatch) {
    CHECK(!test::compareImages(grey(4, 3, 100), grey(3, 4, 100)).sameSize);
    CHECK(!test::compareImages(grey(4, 3, 100), grey(3, 4, 100)).passes);
    CHECK(!test::compareImages(grey(4, 3, 100), grey(4, 4, 100)).passes);
}

TEST(imageCompareToleranceIsTheCallers) {
    const test::ImageComparison exact =
        test::compareImages(grey(2, 2, 100), grey(2, 2, 101), {.maxStepDifference = 0, .maxDifferingShare = 1});
    CHECK(!exact.passes);
    const test::ImageComparison loose =
        test::compareImages(grey(2, 2, 100), grey(2, 2, 101), {.maxStepDifference = 1, .maxDifferingShare = 1});
    CHECK(loose.passes);
}
