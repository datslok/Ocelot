#pragma once

#include "encoding/encodings.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace encoding {

struct BomSniffResult {
    // Nothing when the stream starts with no byte order mark.
    std::optional<Encoding> encoding;
    // How many bytes the mark takes, to skip: 3 for UTF-8, 2 for UTF-16, 0 without one.
    std::size_t length = 0;
};

// https://encoding.spec.whatwg.org/#bom-sniff. The spec peeks three bytes, waiting for them to arrive: start must be
// the stream's first three bytes or more, or the whole stream when it is shorter.
BomSniffResult bomSniff(std::span<const std::uint8_t> start);

} // namespace encoding
