#pragma once

#include "encoding/encodings.h"

#include <optional>
#include <string_view>

namespace encoding {

// https://encoding.spec.whatwg.org/#concept-encoding-get: a label from a page or a header ("utf8", " Latin1 ") to its
// encoding, or nothing when no encoding has that label.
std::optional<Encoding> getEncoding(std::string_view label);

// The encoding's name as the spec writes it ("UTF-8", "windows-1252"), what document.characterSet returns.
std::string_view encodingName(Encoding encoding);

} // namespace encoding
