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

// What the sniffing algorithm knows of a stream besides its bytes.
struct SniffOptions {
    // The encoding Content-Type's charset names, when it names one we support.
    std::optional<encoding::Encoding> transportEncoding;
    // Step 9's default (HtmlSettings::fallbackEncoding).
    encoding::Encoding fallback;
    // The parser's scripting flag, for the head scan's noscript.
    bool scripting;
    // The bytes are a whole file from the local disk, so step 8 may read them as UTF-8 when they are valid UTF-8.
    bool wholeLocalFile;
};

// https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm. bytes is the whole stream (step 3's
// wait is the caller's).
SniffedEncoding sniffEncoding(std::span<const std::uint8_t> bytes, const SniffOptions& options);

} // namespace html
