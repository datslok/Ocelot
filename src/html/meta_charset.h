#pragma once

#include "encoding/encodings.h"
#include "html/token.h"

#include <optional>
#include <string_view>
#include <vector>

namespace html {

// https://html.spec.whatwg.org/multipage/urls-and-fetching.html#algorithm-for-extracting-a-character-encoding-from-a-meta-element:
// the encoding a <meta> element's content attribute names ("text/html; charset=iso-8859-2"), or nothing when it names
// none or one no encoding has. Differs from HTTP on purpose, as the spec says: single quotes, no backslash escapes.
std::optional<encoding::Encoding> extractEncodingFromMeta(std::string_view content);

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead, a start tag "meta", steps 1 and 2: the
// encoding its charset attribute names, else the one http-equiv Content-Type's content names. Labels are ASCII, so a
// value holding a character past it (a character reference's) names none.
std::optional<encoding::Encoding> encodingDeclaredBy(const std::vector<Attribute>& metaAttributes);

// A declared encoding as a page can be in, as the prescan's steps and change the encoding's steps 2 and 3 map it: a
// page declaring UTF-16 in ASCII bytes is not in it, so UTF-8; x-user-defined is windows-1252.
encoding::Encoding encodingForDeclaration(encoding::Encoding declared);

} // namespace html
