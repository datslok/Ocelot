#pragma once

#include "encoding/encodings.h"

#include <optional>
#include <string_view>

namespace html {

// https://html.spec.whatwg.org/multipage/urls-and-fetching.html#algorithm-for-extracting-a-character-encoding-from-a-meta-element:
// the encoding a <meta> element's content attribute names ("text/html; charset=iso-8859-2"), or nothing when it names
// none or one no encoding has. Differs from HTTP on purpose, as the spec says: single quotes, no backslash escapes.
std::optional<encoding::Encoding> extractEncodingFromMeta(std::string_view content);

} // namespace html
