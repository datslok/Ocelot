#pragma once

#include "encoding/encodings.h"

#include <cstdint>
#include <optional>
#include <span>

namespace html {

// The encoding a page's <meta> declares, found before parsing by tokenizing its bytes as the parser will: every tag
// starting in the first 1024 bytes, and past them for as long as the tree builder would stay in the head (and start
// no template). The prescan whatwg/html#6962 proposes, as Blink, WebKit, Firefox and Ladybird look; the spec instead
// prescans 1024 bytes and lets a later meta change the encoding (docs/research/LATE_META.md). scripting is the
// parser's scripting flag, which decides how noscript reads.
std::optional<encoding::Encoding> scanHeadForEncoding(std::span<const std::uint8_t> bytes, bool scripting);

} // namespace html
