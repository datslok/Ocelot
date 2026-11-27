#include "base/byte_view.h"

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

void ByteView::throwOutside(std::size_t offset, std::size_t length) const {
    throw std::out_of_range(std::format("reading {} bytes at {} of a {}-byte view", length, offset, bytes.size()));
}

} // namespace base
