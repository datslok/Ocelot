#pragma once

#include "core/settings_visitor.h"
#include "encoding/encodings.h"

#include <array>

namespace html {

// The encodings the fallback may be: windows-1252, the spec's default for every locale it does not list, UTF-8,
// which it suggests where pages' encodings can be prescribed, then its table's suggestions by locale in its order
// (https://html.spec.whatwg.org/multipage/parsing.html#determining-the-character-encoding).
inline constexpr std::array<encoding::Encoding, 16> fallbackEncodings = {
    encoding::Encoding::windows1252, encoding::Encoding::utf8,        encoding::Encoding::windows1256,
    encoding::Encoding::windows1254, encoding::Encoding::windows1251, encoding::Encoding::windows1250,
    encoding::Encoding::iso8859_7,   encoding::Encoding::windows1257, encoding::Encoding::windows1255,
    encoding::Encoding::iso8859_2,   encoding::Encoding::shiftJis,    encoding::Encoding::eucKr,
    encoding::Encoding::windows874,  encoding::Encoding::windows1258, encoding::Encoding::gbk,
    encoding::Encoding::big5,
};

// Their names as the spec writes them, as settings.cfg and set take them, in the same order.
inline constexpr std::array<const char*, 16> fallbackEncodingNames = {
    "windows-1252", "UTF-8",        "windows-1256", "windows-1254", "windows-1251", "windows-1250",
    "ISO-8859-7",   "windows-1257", "windows-1255", "ISO-8859-2",   "Shift_JIS",    "EUC-KR",
    "windows-874",  "windows-1258", "GBK",          "Big5",
};

struct HtmlSettings {
    // The encoding of a page that declares none (encoding_sniffing.h, step 9): windows-1252, as the spec suggests
    // for most locales and Firefox uses (docs/research/ENCODING.md).
    encoding::Encoding fallbackEncoding = encoding::Encoding::windows1252;
};

void visit(HtmlSettings& settings, core::SettingsVisitor& visitor);

} // namespace html
