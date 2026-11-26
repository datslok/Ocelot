#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace base {

// A view of bytes someone else owns, read as big-endian numbers, as fonts and PNG store them. The bytes must outlive
// the view.
//
// Bad input is caught by slice(), the one check that can fail: a format slices out each structure at the size it
// needs, then reads inside it freely. A read past the view's end is then a bug in the reading code, not in the input,
// and throws std::out_of_range rather than reading memory it does not own.
class ByteView {
public:
    ByteView() = default;
    explicit ByteView(std::span<const std::uint8_t> viewed) : bytes(viewed) {}

    std::size_t size() const {
        return bytes.size();
    }

    // The length bytes from offset; nothing when any of them lies outside this view. 64-bit, so an offset and a
    // length read from a file as two 32-bit numbers cannot wrap around when added.
    std::optional<ByteView> slice(std::uint64_t offset, std::uint64_t length) const;
    // The bytes from offset to the end.
    std::optional<ByteView> sliceFrom(std::uint64_t offset) const;

    std::uint8_t u8(std::size_t offset) const;
    std::uint16_t u16(std::size_t offset) const;
    std::int16_t i16(std::size_t offset) const;
    std::uint32_t u32(std::size_t offset) const;

private:
    // Throws std::out_of_range unless the length bytes from offset lie inside.
    void requireInside(std::size_t offset, std::size_t length) const;

    std::span<const std::uint8_t> bytes;
};

} // namespace base
