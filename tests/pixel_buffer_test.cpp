#include "test.h"

#include "base/pixel_buffer.h"
#include "base/rect.h"

#include <climits>
#include <stdexcept>
#include <vector>

using base::PixelBuffer;
using base::Rect;

namespace {

bool sizeThrows(int width, int height) {
    try {
        PixelBuffer buffer(width, height);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

TEST(pixelPacking) {
    CHECK_EQUAL(base::rgb(0x12, 0x34, 0x56), 0x00123456u);
}

TEST(newBufferIsBlackAndWhollyDamaged) {
    PixelBuffer buffer(4, 3);
    CHECK_EQUAL(buffer.width(), 4);
    CHECK_EQUAL(buffer.height(), 3);
    CHECK_EQUAL(buffer.pixel(3, 2), 0u);
    CHECK_EQUAL(buffer.takeDamage(), (std::vector<Rect>{{.x = 0, .y = 0, .width = 4, .height = 3}}));
    CHECK(buffer.takeDamage().empty());
}

TEST(fillPaintsOnlyItsRect) {
    PixelBuffer buffer(4, 3);
    buffer.takeDamage();
    buffer.fill(Rect{.x = 1, .y = 1, .width = 2, .height = 1}, base::rgb(255, 0, 0));
    CHECK_EQUAL(buffer.pixel(0, 1), 0u);
    CHECK_EQUAL(buffer.pixel(1, 1), 0xFF0000u);
    CHECK_EQUAL(buffer.pixel(2, 1), 0xFF0000u);
    CHECK_EQUAL(buffer.pixel(3, 1), 0u);
    CHECK_EQUAL(buffer.pixel(1, 0), 0u);
    CHECK_EQUAL(buffer.pixel(1, 2), 0u);
    CHECK_EQUAL(buffer.takeDamage(), (std::vector<Rect>{{.x = 1, .y = 1, .width = 2, .height = 1}}));
}

TEST(fillIsClippedToTheBuffer) {
    PixelBuffer buffer(4, 3);
    buffer.takeDamage();
    buffer.fill(Rect{.x = -5, .y = 2, .width = 7, .height = 100}, base::rgb(0, 0, 255));
    CHECK_EQUAL(buffer.pixel(0, 2), 0xFFu);
    CHECK_EQUAL(buffer.pixel(1, 2), 0xFFu);
    CHECK_EQUAL(buffer.pixel(2, 2), 0u);
    CHECK_EQUAL(buffer.takeDamage(), (std::vector<Rect>{{.x = 0, .y = 2, .width = 2, .height = 1}}));
    buffer.fill(Rect{.x = INT_MAX - 1, .y = 0, .width = 10, .height = 10}, base::rgb(1, 1, 1));
    buffer.fill(Rect{.x = 10, .y = 0, .width = 10, .height = 10}, base::rgb(1, 1, 1));
    CHECK(buffer.takeDamage().empty());
}

TEST(rowsAreTheBuffersPixels) {
    PixelBuffer buffer(3, 2);
    buffer.fill(Rect{.x = 2, .y = 1, .width = 1, .height = 1}, base::rgb(0, 255, 0));
    CHECK_EQUAL(buffer.row(1).size(), 3u);
    CHECK_EQUAL(buffer.row(1)[2], 0xFF00u);
}

TEST(resizeClearsAndDamagesWhole) {
    PixelBuffer buffer(2, 2);
    buffer.fill(buffer.bounds(), base::rgb(9, 9, 9));
    buffer.takeDamage();
    buffer.resize(3, 1);
    CHECK_EQUAL(buffer.bounds(), (Rect{.x = 0, .y = 0, .width = 3, .height = 1}));
    CHECK_EQUAL(buffer.pixel(0, 0), 0u);
    CHECK_EQUAL(buffer.takeDamage(), (std::vector<Rect>{{.x = 0, .y = 0, .width = 3, .height = 1}}));
}

// A minimised window is 0 by 0; anything past the largest side or negative is a caller's mistake.
TEST(bufferSizeLimits) {
    CHECK(!sizeThrows(0, 0));
    CHECK(!sizeThrows(base::maxPixelBufferSide, 1));
    CHECK(sizeThrows(base::maxPixelBufferSide + 1, 1));
    CHECK(sizeThrows(1, -1));
}

TEST(pixelOutsideThrows) {
    PixelBuffer buffer(2, 2);
    bool threw = false;
    try {
        buffer.pixel(2, 0);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    CHECK(threw);
}

namespace {

bool changeRowThrows(PixelBuffer& buffer, int x, int y, int width) {
    try {
        buffer.changeRow(x, y, width);
    } catch (const std::out_of_range&) {
        return true;
    }
    return false;
}

} // namespace

TEST(changeRowChangesItsPixelsAndRecordsThem) {
    PixelBuffer buffer(4, 3);
    buffer.takeDamage();
    for (base::Pixel& pixel : buffer.changeRow(1, 2, 2)) {
        pixel = base::rgb(1, 2, 3);
    }
    CHECK_EQUAL(buffer.pixel(0, 2), 0u);
    CHECK_EQUAL(buffer.pixel(1, 2), base::rgb(1, 2, 3));
    CHECK_EQUAL(buffer.pixel(2, 2), base::rgb(1, 2, 3));
    CHECK_EQUAL(buffer.pixel(3, 2), 0u);
    CHECK((buffer.takeDamage() == std::vector<Rect>{Rect{.x = 1, .y = 2, .width = 2, .height = 1}}));
}

TEST(changeRowOutsideThrows) {
    PixelBuffer buffer(4, 3);
    CHECK(!changeRowThrows(buffer, 0, 2, 4));
    CHECK(changeRowThrows(buffer, 1, 0, 4));
    CHECK(changeRowThrows(buffer, -1, 0, 1));
    CHECK(changeRowThrows(buffer, 0, 3, 1));
    CHECK(changeRowThrows(buffer, 0, -1, 1));
    CHECK(changeRowThrows(buffer, 0, 0, -1));
    CHECK(changeRowThrows(buffer, INT_MAX, 0, 2));
}
