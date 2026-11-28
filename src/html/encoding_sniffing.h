#pragma once

#include "encoding/encodings.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#concept-encoding-confidence: certain when nothing may change
// the encoding later, tentative when a <meta> met by the parser may, irrelevant when no decoding is needed.
enum class Confidence { tentative, certain, irrelevant };

struct SniffedEncoding {
    encoding::Encoding encoding;
    Confidence confidence;

    bool operator==(const SniffedEncoding&) const = default;
};

// How many bytes the prescan reads: where the spec requires declarations to sit and encourages browsers to stop, so
// a page never waits for more (and no clock decides, unlike a wait in milliseconds).
inline constexpr std::size_t prescanLength = 1024;

// https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm. start is the stream's first
// prescanLength bytes, or the whole stream when it is shorter (step 3's wait is the caller's). transportEncoding is
// the encoding Content-Type's charset names, when it names one we support.
SniffedEncoding sniffEncoding(std::span<const std::uint8_t> start, std::optional<encoding::Encoding> transportEncoding,
                              encoding::Encoding fallback);

} // namespace html
