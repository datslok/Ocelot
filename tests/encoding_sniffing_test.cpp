#include "test.h"

#include "core/settings_file.h"
#include "encoding/get_encoding.h"
#include "html/encoding_sniffing.h"
#include "html/html_settings.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The encoding sniffing algorithm's order
// (https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm) and the fallback setting.

namespace {

using encoding::Encoding;
using html::Confidence;

html::SniffedEncoding sniff(std::string_view text, std::optional<Encoding> transport = std::nullopt,
                            Encoding fallback = Encoding::windows1252, bool wholeLocalFile = false) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    return html::sniffEncoding(
        bytes,
        {.transportEncoding = transport, .fallback = fallback, .scripting = false, .wholeLocalFile = wholeLocalFile});
}

html::SniffedEncoding sniffLocalFile(std::string_view text) {
    return sniff(text, std::nullopt, Encoding::windows1252, true);
}

html::SniffedEncoding sniffed(Encoding encoding, Confidence confidence) {
    return {.encoding = encoding, .confidence = confidence};
}

} // namespace

// A byte order mark beats Content-Type, which beats a meta, which beats the fallback.
TEST(sniffingGoesInTheSpecsOrder) {
    CHECK(sniff("\xEF\xBB\xBF<meta charset=koi8-r>", Encoding::koi8U) == sniffed(Encoding::utf8, Confidence::certain));
    CHECK(sniff("\xFF\xFE", Encoding::koi8U) == sniffed(Encoding::utf16le, Confidence::certain));
    CHECK(sniff("<meta charset=koi8-r>", Encoding::koi8U) == sniffed(Encoding::koi8U, Confidence::certain));
    CHECK(sniff("<meta charset=koi8-r>") == sniffed(Encoding::koi8R, Confidence::tentative));
    CHECK(sniff("<p>hello") == sniffed(Encoding::windows1252, Confidence::tentative));
    CHECK(sniff("<p>hello", std::nullopt, Encoding::utf8) == sniffed(Encoding::utf8, Confidence::tentative));
}

// Step 5 is the head scan (tests/head_scan_test.cpp): past the first 1024 bytes while the head is open, not after.
TEST(sniffingScansTheHead) {
    const std::string meta = "<meta charset=koi8-r>";
    const std::string pastTheKilobyte = std::string(html::prescanLength, ' ');
    CHECK(sniff(pastTheKilobyte + meta) == sniffed(Encoding::koi8R, Confidence::tentative));
    CHECK(sniff("<p>" + pastTheKilobyte + meta) == sniffed(Encoding::windows1252, Confidence::tentative));
}

// The prescan's XML declaration checks stay around the head scan: UTF-16 first, plain XML when it finds nothing.
TEST(sniffingKeepsTheXmlDeclarations) {
    CHECK(sniff(std::string("<\0?\0x\0", 6)) == sniffed(Encoding::utf16le, Confidence::tentative));
    CHECK(sniff(std::string("\0<\0?\0x", 6)) == sniffed(Encoding::utf16be, Confidence::tentative));
    CHECK(sniff("<?xml version=\"1.0\" encoding=\"koi8-r\"?>") == sniffed(Encoding::koi8R, Confidence::tentative));
    CHECK(sniff("<?xml version=\"1.0\" encoding=\"koi8-r\"?><meta charset=iso-8859-2>") ==
          sniffed(Encoding::iso8859_2, Confidence::tentative));
}

// Every choice the setting offers names its encoding by the spec's own name, and windows-1252 comes first.
TEST(fallbackChoicesAreNamedAsTheSpecNamesThem) {
    for (std::size_t index = 0; index < html::fallbackEncodings.size(); ++index) {
        CHECK_EQUAL(encoding::encodingName(html::fallbackEncodings[index]),
                    std::string_view(html::fallbackEncodingNames[index]));
    }
    CHECK(html::fallbackEncodings[0] == Encoding::windows1252);
    CHECK(html::HtmlSettings{}.fallbackEncoding == Encoding::windows1252);
}

// The setting takes the spec's names, and refuses an encoding it does not offer.
TEST(fallbackIsSetByName) {
    html::HtmlSettings settings;
    const core::SettingsWalk walk = [&settings](core::SettingsVisitor& visitor) {
        visitor.group("HTML", [&] { html::visit(settings, visitor); });
    };
    CHECK(core::setSetting(walk, "html.fallbackEncoding", "Shift_JIS").outcome == core::SettingOutcome::Set);
    CHECK(settings.fallbackEncoding == Encoding::shiftJis);
    CHECK(core::setSetting(walk, "html.fallbackEncoding", "UTF-16LE").outcome == core::SettingOutcome::Refused);
    CHECK(settings.fallbackEncoding == Encoding::shiftJis);
}

// Step 8 for a whole local file, as Firefox, Chrome and Ladybird: valid UTF-8 is UTF-8, tentative; anything else, or a
// page that may still be arriving, gets the fallback.
TEST(sniffingReadsAValidUtf8LocalFileAsUtf8) {
    CHECK(sniffLocalFile("<p>caf\xC3\xA9") == sniffed(Encoding::utf8, Confidence::tentative));
    CHECK(sniffLocalFile("<p>plain") == sniffed(Encoding::utf8, Confidence::tentative));
    CHECK(sniffLocalFile("<p>caf\xE9") == sniffed(Encoding::windows1252, Confidence::tentative));
    CHECK(sniff("<p>caf\xC3\xA9") == sniffed(Encoding::windows1252, Confidence::tentative));
}

// Step 8 comes after a declaration: a meta wins over bytes that happen to be valid UTF-8.
TEST(sniffingPrefersADeclarationToTheUtf8Check) {
    CHECK(sniffLocalFile("<meta charset=koi8-r>caf\xC3\xA9") == sniffed(Encoding::koi8R, Confidence::tentative));
}
