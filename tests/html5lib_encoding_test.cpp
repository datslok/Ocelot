#include "test.h"

#include "encoding/get_encoding.h"
#include "html/encoding_sniffing.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// html5lib-tests' encoding tests (https://github.com/html5lib/html5lib-tests/tree/master/encoding): each record's
// bytes sniffed as a page with no Content-Type charset and windows-1252 as the fallback, the answer compared with
// the encoding its label names. The scripted test needs JS and the chardet folder has no answers, so both are left
// out.

namespace {

struct EncodingTest {
    std::string data;
    std::string expected;
};

constexpr std::string_view folder = "build/third_party/html5lib-tests/encoding/";

// Records are "#data\n" bytes "\n#encoding\n" label "\n", the next starting at the next "#data\n". The bytes may hold
// anything but that separator, blank lines and other encodings included, so they are cut at it, not by line.
std::vector<EncodingTest> readTests(std::string_view file) {
    const std::string text = test::readSourceFile(std::string(folder) + std::string(file));
    constexpr std::string_view dataMark = "#data\n";
    constexpr std::string_view encodingMark = "\n#encoding\n";
    std::vector<EncodingTest> tests;
    std::size_t at = text.find(dataMark);
    while (at != std::string::npos) {
        const std::size_t dataStart = at + dataMark.size();
        const std::size_t dataEnd = text.find(encodingMark, dataStart);
        REQUIRE(dataEnd != std::string::npos);
        const std::size_t labelStart = dataEnd + encodingMark.size();
        const std::size_t labelEnd = text.find('\n', labelStart);
        tests.push_back({.data = text.substr(dataStart, dataEnd - dataStart),
                         .expected = text.substr(labelStart, labelEnd - labelStart)});
        at = text.find(dataMark, labelEnd);
    }
    return tests;
}

// Records whose <meta> comes after the first 1024 bytes, past what the prescan reads: html5lib expects the parser to
// find it there, by the spec's "change the encoding". Until then they get the fallback, checked so this list must
// shrink the day they pass.
struct WaitingRecord {
    std::string_view file;
    std::size_t number;
};

constexpr std::array<WaitingRecord, 7> waitingForTheParser = {{
    // Only ASCII before the <meta>, so switching decoders on the fly will do (the tree builder's late meta, phase 2).
    {.file = "tests1.dat", .number = 48},
    {.file = "tests1.dat", .number = 49},
    {.file = "tests1.dat", .number = 50},
    {.file = "tests1.dat", .number = 51},
    {.file = "tests1.dat", .number = 52},
    {.file = "tests1.dat", .number = 53},
    // A 0xFE before the <meta>, read differently in the two encodings, so the page must be parsed again (phase 4).
    {.file = "tests1.dat", .number = 54},
}};

bool isWaiting(std::string_view file, std::size_t number) {
    return std::ranges::any_of(waitingForTheParser, [&](const WaitingRecord& record) {
        return record.file == file && record.number == number;
    });
}

// Every record of one file; a failure names the file and the record's number from 1, and what was found.
void runFile(std::string_view file, std::size_t expectedCount) {
    const std::vector<EncodingTest> tests = readTests(file);
    CHECK_EQUAL(tests.size(), expectedCount);
    for (std::size_t index = 0; index < tests.size(); ++index) {
        const EncodingTest& current = tests[index];
        const std::vector<std::uint8_t> bytes(current.data.begin(), current.data.end());
        const html::SniffedEncoding sniffed = html::sniffEncoding(bytes, std::nullopt, encoding::Encoding::windows1252);
        std::optional<encoding::Encoding> expected = encoding::getEncoding(current.expected);
        REQUIRE(expected.has_value());
        if (isWaiting(file, index + 1)) {
            expected = encoding::Encoding::windows1252;
        }
        CHECK_EQUAL(std::format("{} #{}: {}", file, index + 1, encoding::encodingName(sniffed.encoding)),
                    std::format("{} #{}: {}", file, index + 1, encoding::encodingName(*expected)));
    }
}

} // namespace

TEST(html5libEncodingTests1) {
    runFile("tests1.dat", 59);
}

TEST(html5libEncodingTests2) {
    runFile("tests2.dat", 22);
}

TEST(html5libEncodingYahooJapan) {
    runFile("test-yahoo-jp.dat", 1);
}
