#pragma once

#include "encoding/encodings.h"

#include <cstdint>
#include <optional>
#include <span>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#prescan-a-byte-stream-to-determine-its-encoding: the encoding a
// <meta> in the bytes declares, else what an XML declaration at their start names, else nothing. Its end condition is
// the end of the bytes: the caller passes as many as it scans. Kept for XHR, whose spec asks for it over the first
// 1024 bytes; pages are sniffed with head_scan.h instead (docs/research/LATE_META.md).
std::optional<encoding::Encoding> prescan(std::span<const std::uint8_t> bytes);

// The prescan's step 2: "<?x" in UTF-16LE or UTF-16BE at the bytes' start names that encoding.
std::optional<encoding::Encoding> getUtf16XmlDeclarationEncoding(std::span<const std::uint8_t> bytes);

// https://html.spec.whatwg.org/multipage/parsing.html#concept-get-xml-encoding-when-sniffing: the encoding an XML
// declaration (<?xml version="1.0" encoding="...">) at the start of the bytes names.
std::optional<encoding::Encoding> getXmlEncoding(std::span<const std::uint8_t> bytes);

} // namespace html
