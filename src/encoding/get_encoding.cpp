#include "encoding/get_encoding.h"

#include "base/ascii.h"

#include <algorithm>
#include <array>

namespace encoding {

std::optional<Encoding> getEncoding(std::string_view label) {
    // Step 1: remove any leading and trailing ASCII whitespace.
    label = base::stripAsciiWhitespace(label);

    // Step 2: an ASCII case-insensitive match against the labels. One longer than every label fails here, so its
    // lowercase copy fits a fixed buffer, whatever length a page sends.
    if (label.empty() || label.size() > longestLabel) {
        return std::nullopt;
    }
    std::array<char, longestLabel> buffer{};
    std::ranges::transform(label, buffer.begin(), [](char character) { return base::asciiLower(character); });
    const std::string_view lowered(buffer.data(), label.size());

    const auto found = std::ranges::lower_bound(labels, lowered, {}, &Label::label);
    if (found == labels.end() || found->label != lowered) {
        return std::nullopt;
    }
    return found->encoding;
}

std::string_view encodingName(Encoding encoding) {
    return encodingNames.at(static_cast<std::size_t>(encoding));
}

} // namespace encoding
