#include "test.h"

#include "base/ascii.h"
#include "encoding/get_encoding.h"
#include "encoding/make_decoder.h"
#include "encoding/single_byte_indexes.h"

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The 28 legacy single-byte decoders, every byte of each checked against the spec's indexes.json as downloaded,
// read here apart from the generator (https://encoding.spec.whatwg.org/#legacy-single-byte-encodings).

namespace {

using encoding::Encoding;

constexpr std::string_view indexesPath = "build/third_party/encoding/indexes/indexes.json";

// One index of indexes.json, which holds "name": [entries, ...] with each entry a number or null. Only that shape
// is read: anything else fails the test.
std::vector<std::optional<std::uint32_t>> readIndex(const std::string& json, std::string_view name) {
    const std::string key = "\"" + std::string(name) + "\":";
    const std::size_t keyAt = json.find(key);
    REQUIRE(keyAt != std::string::npos);
    const std::size_t open = json.find('[', keyAt);
    const std::size_t close = json.find(']', open);
    REQUIRE(open != std::string::npos && close != std::string::npos);
    std::vector<std::optional<std::uint32_t>> entries;
    std::string_view list(json.data() + open + 1, close - open - 1);
    while (!list.empty()) {
        const std::size_t comma = list.find(',');
        const std::string_view entry = base::stripAsciiWhitespace(list.substr(0, comma));
        if (entry == "null") {
            entries.push_back(std::nullopt);
        } else {
            std::uint32_t value = 0;
            const auto [end, error] = std::from_chars(entry.data(), entry.data() + entry.size(), value);
            REQUIRE(error == std::errc{} && end == entry.data() + entry.size());
            entries.push_back(value);
        }
        list = comma == std::string_view::npos ? std::string_view() : list.substr(comma + 1);
    }
    return entries;
}

// The spec names each index after its encoding, lowercase, but ISO-8859-8-I reads ISO-8859-8's.
std::string indexNameOf(Encoding encoding) {
    if (encoding == Encoding::iso8859_8I) {
        return "iso-8859-8";
    }
    std::string name;
    for (char character : encoding::encodingName(encoding)) {
        name += base::asciiLower(character);
    }
    return name;
}

std::u16string decodeAllBytes(Encoding encoding) {
    std::vector<std::uint8_t> bytes;
    for (int byte = 0; byte <= 0xFF; ++byte) {
        bytes.push_back(static_cast<std::uint8_t>(byte));
    }
    return encoding::decode(bytes, encoding);
}

} // namespace

// The single-byte encodings are the 28 after UTF-8 in the spec's order, IBM866 to x-mac-cyrillic.
TEST(singleByteEncodingsAreTheSpecsTwentyEight) {
    for (std::size_t value = 0; value < encoding::encodingCount; ++value) {
        const bool isSingleByte = value >= 1 && value <= 28;
        CHECK_EQUAL(encoding::singleByteIndex(static_cast<Encoding>(value)) != nullptr, isSingleByte);
    }
    CHECK(encoding::singleByteIndex(Encoding::ibm866) != nullptr);
    CHECK(encoding::singleByteIndex(Encoding::xMacCyrillic) != nullptr);
}

// Each of the 256 bytes of each encoding: ASCII as itself, the rest as the index says, U+FFFD where it says null.
TEST(everyByteOfEverySingleByteEncodingMatchesTheIndex) {
    const std::string json = test::readSourceFile(indexesPath);
    for (std::size_t value = 1; value <= 28; ++value) {
        const auto encoding = static_cast<Encoding>(value);
        const std::vector<std::optional<std::uint32_t>> index = readIndex(json, indexNameOf(encoding));
        REQUIRE_EQUAL(index.size(), std::size_t{128});
        const std::u16string decoded = decodeAllBytes(encoding);
        REQUIRE_EQUAL(decoded.size(), std::size_t{256});
        for (std::size_t byte = 0; byte < 256; ++byte) {
            const std::uint32_t expected = byte < 0x80 ? byte : index[byte - 0x80].value_or(0xFFFD);
            CHECK_EQUAL(std::uint32_t{decoded[byte]}, expected);
        }
    }
}

// A few entries by hand, from the spec's index pages: windows-1252's euro sign, its C1 controls kept, Latin-1's
// letters; ISO-8859-8's holes.
TEST(singleByteSpotChecks) {
    const std::vector<std::uint8_t> bytes = {'A', 0x80, 0x81, 0x9F, 0xE9};
    CHECK_EQUAL(encoding::decode(bytes, Encoding::windows1252),
                std::u16string(u"A\U000020AC\U00000081\U00000178\U000000E9"));
    CHECK_EQUAL(encoding::decode(bytes, *encoding::getEncoding("latin1")),
                encoding::decode(bytes, Encoding::windows1252));
    const std::vector<std::uint8_t> hebrew = {0xA1, 0xE0, 0xFF};
    CHECK_EQUAL(encoding::decode(hebrew, Encoding::iso8859_8), std::u16string(u"\U0000FFFD\U000005D0\U0000FFFD"));
    CHECK_EQUAL(encoding::decode(hebrew, Encoding::iso8859_8I), encoding::decode(hebrew, Encoding::iso8859_8));
}
