#include "base/byte_view.h"

#include <bit>
#include <format>
#include <stdexcept>

namespace base {

std::optional<ByteView> ByteView::slice(std::uint64_t offset, std::uint64_t length) const {
    // Offset first, so size - offset cannot wrap below zero.
    if (offset > bytes.size() || length > bytes.size() - offset) {
        return std::nullopt;
    }
    return ByteView(bytes.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(length)));
}

std::optional<ByteView> ByteView::sliceFrom(std::uint64_t offset) const {
    if (offset > bytes.size()) {
        return std::nullopt;
    }
    return ByteView(bytes.subspan(static_cast<std::size_t>(offset)));
}

void ByteView::requireInside(std::size_t offset, std::size_t length) const {
    if (offset > bytes.size() || length > bytes.size() - offset) {
        throw std::out_of_range(std::format("reading {} bytes at {} of a {}-byte view", length, offset, bytes.size()));
    }
}

std::uint8_t ByteView::u8(std::size_t offset) const {
    requireInside(offset, 1);
    return bytes[offset];
}

std::uint16_t ByteView::u16(std::size_t offset) const {
    requireInside(offset, 2);
    return static_cast<std::uint16_t>(bytes[offset] << 8 | bytes[offset + 1]);
}

// Two's complement, as the formats store signed numbers.
std::int16_t ByteView::i16(std::size_t offset) const {
    return std::bit_cast<std::int16_t>(u16(offset));
}

std::uint32_t ByteView::u32(std::size_t offset) const {
    requireInside(offset, 4);
    return static_cast<std::uint32_t>(bytes[offset]) << 24 | static_cast<std::uint32_t>(bytes[offset + 1]) << 16 |
           static_cast<std::uint32_t>(bytes[offset + 2]) << 8 | static_cast<std::uint32_t>(bytes[offset + 3]);
}

} // namespace base
