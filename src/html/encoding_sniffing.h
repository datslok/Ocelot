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

// The first 1024 bytes: where the spec requires declarations to sit and encourages the prescan to stop, so a page
// never waits on a clock (unlike a wait in milliseconds). The head scan looks at every tag starting in them.
inline constexpr std::size_t prescanLength = 1024;

// https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm. bytes is the whole stream (step 3's
// wait is the caller's). transportEncoding is the encoding Content-Type's charset names, when it names one we
// support; scripting is the parser's scripting flag, for the head scan's noscript.
SniffedEncoding sniffEncoding(std::span<const std::uint8_t> bytes, std::optional<encoding::Encoding> transportEncoding,
                              encoding::Encoding fallback, bool scripting);

} // namespace html
