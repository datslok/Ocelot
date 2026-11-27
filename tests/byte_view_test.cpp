#include "test.h"

#include "base/byte_view.h"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

const std::vector<std::uint8_t> bytes = {0x12, 0x34, 0x56, 0x78, 0xFF, 0xFE};

// Whether reading throws std::out_of_range, as a read past the view's end must.
template <typename Read>
bool readThrows(Read read) {
    try {
        read();
    } catch (const std::out_of_range&) {
        return true;
    }
    return false;
}

} // namespace

// Big-endian: the first byte is the highest.
TEST(byteViewReadsBigEndian) {
    const base::ByteView view(bytes);
    CHECK_EQUAL(view.size(), 6u);
    CHECK_EQUAL(view.u8(0), 0x12);
    CHECK_EQUAL(view.u16(0), 0x1234);
    CHECK_EQUAL(view.u16(1), 0x3456);
    CHECK_EQUAL(view.u32(0), 0x12345678u);
    CHECK_EQUAL(view.u32(2), 0x5678FFFEu);
}

// Signed 16-bit numbers are two's complement: 0xFFFE is -2.
TEST(byteViewReadsSigned) {
    const base::ByteView view(bytes);
    CHECK_EQUAL(view.i16(4), -2);
    CHECK_EQUAL(view.i16(0), 0x1234);
}

TEST(byteViewSliceInside) {
    const base::ByteView view(bytes);
    const auto middle = view.slice(2, 3);
    REQUIRE(middle.has_value());
    CHECK_EQUAL(middle->size(), 3u);
    CHECK_EQUAL(middle->u16(0), 0x5678);
    CHECK(view.slice(6, 0).has_value());
    CHECK(view.slice(0, 6).has_value());
    const auto rest = view.sliceFrom(4);
    REQUIRE(rest.has_value());
    CHECK_EQUAL(rest->u16(0), 0xFFFE);
}

// A slice reaching past the end is nothing, however large the numbers: an offset and a length that wrap around when
// added must not look small.
TEST(byteViewSliceOutside) {
    const base::ByteView view(bytes);
    CHECK(!view.slice(5, 2).has_value());
    CHECK(!view.slice(7, 0).has_value());
    CHECK(!view.sliceFrom(7).has_value());
    CHECK(!view.slice(1, std::numeric_limits<std::uint64_t>::max()).has_value());
    CHECK(!view.slice(std::numeric_limits<std::uint64_t>::max(), 2).has_value());
    CHECK(!view.slice(0xFFFFFFFFu, 0xFFFFFFFFu).has_value());
}

// A read past the end is a bug in the reading code, not in the input: it throws.
TEST(byteViewReadPastEndThrows) {
    const base::ByteView view(bytes);
    CHECK(readThrows([&] { view.u8(6); }));
    CHECK(readThrows([&] { view.u16(5); }));
    CHECK(readThrows([&] { view.i16(5); }));
    CHECK(readThrows([&] { view.u32(3); }));
    CHECK(readThrows([&] { view.u32(std::numeric_limits<std::size_t>::max()); }));
    CHECK(!readThrows([&] { view.u8(5); }));
    CHECK(!readThrows([&] { view.u16(4); }));
    CHECK(!readThrows([&] { view.u32(2); }));
}

// A slice reads from its own start and ends at its own end, not the whole view's.
TEST(byteViewSliceBounds) {
    const base::ByteView view(bytes);
    const auto middle = view.slice(1, 2);
    REQUIRE(middle.has_value());
    CHECK_EQUAL(middle->u8(0), 0x34);
    CHECK(readThrows([&] { middle->u8(2); }));
    CHECK(!middle->slice(1, 2).has_value());
}
