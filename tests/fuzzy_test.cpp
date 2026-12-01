#include "test.h"

#include "fuzzy.h"

#include <cstdint>
#include <string>

// WPT's <meta name=fuzzy> (docs/research/REFTESTS.md): its content parsed as wptrunner's manifest parses it
// (tools/manifest/sourcefile.py, SourceFile.fuzzy), and two pictures' differences checked as check_pass does
// (tools/wptrunner/wptrunner/executors/base.py).

namespace {

test::FuzzyRange range(std::uint64_t min, std::uint64_t max) {
    return {.min = min, .max = max};
}

// The parsed value, or the error's text, to compare in one check.
std::string parsed(std::string_view content) {
    const std::expected<test::FuzzyMeta, std::string> meta = test::parseFuzzy(content);
    if (!meta) {
        return "error: " + meta.error();
    }
    const test::Fuzzy& fuzzy = meta->fuzzy;
    return (meta->reference ? *meta->reference + ": " : std::string()) + std::to_string(fuzzy.maxDifference.min) + "-" +
           std::to_string(fuzzy.maxDifference.max) + ";" + std::to_string(fuzzy.totalPixels.min) + "-" +
           std::to_string(fuzzy.totalPixels.max);
}

} // namespace

TEST(fuzzyTakesNamedValues) {
    CHECK_EQUAL(parsed("maxDifference=15;totalPixels=300"), "15-15;300-300");
    CHECK_EQUAL(parsed("totalPixels=300;maxDifference=15"), "15-15;300-300");
    CHECK_EQUAL(parsed(" maxDifference = 1 - 2 ; totalPixels= 3 "), "1-2;3-3");
}

// Values without names fill maxDifference, then totalPixels, whichever the names leave.
TEST(fuzzyTakesValuesByPlace) {
    CHECK_EQUAL(parsed("15;300"), "15-15;300-300");
    CHECK_EQUAL(parsed("10-15;200-300"), "10-15;200-300");
    CHECK_EQUAL(parsed("totalPixels=300;15"), "15-15;300-300");
}

// A reference's own value: the URL before the last colon.
TEST(fuzzyTakesAReferencePrefix) {
    CHECK_EQUAL(parsed("ref.html:10-15;200-300"), "ref.html: 10-15;200-300");
    CHECK_EQUAL(parsed("a:b.html:1;2"), "a:b.html: 1-1;2-2");
}

// The manifest's errors, by its words.
TEST(fuzzyRefusesWhatTheManifestRefuses) {
    CHECK_EQUAL(parsed("15"), "error: Malformed fuzzy value 15");
    CHECK_EQUAL(parsed("1;2;3"), "error: Malformed fuzzy value 1;2;3");
    CHECK_EQUAL(parsed("size=1;2"), "error: size is not a valid fuzzy property");
    CHECK_EQUAL(parsed("maxDifference=1;maxDifference=2"), "error: Got multiple values for argument maxDifference");
    CHECK_EQUAL(parsed("a;2"), "error: Fuzzy value a must be a range of integers");
    CHECK_EQUAL(parsed("5x;2"), "error: Fuzzy value 5x must be a range of integers");
    CHECK_EQUAL(parsed("1;"), "error: Fuzzy value  must be a range of integers");
    CHECK_EQUAL(parsed("1-2-3;4"), "error: Fuzzy value 1-2-3 must be a range of integers");
}

// Without fuzzy, or with 0-0 for both, nothing may differ.
TEST(fuzzyAbsentMeansExact) {
    CHECK(test::equalWithin(std::nullopt, 0, 0));
    CHECK(!test::equalWithin(std::nullopt, 1, 1));
    const test::Fuzzy zero{.maxDifference = range(0, 0), .totalPixels = range(0, 0)};
    CHECK(test::equalWithin(zero, 0, 0));
    CHECK(!test::equalWithin(zero, 1, 1));
}

// Both counts within their ranges, minimums included: fewer differences than the minimum fail too.
TEST(fuzzyNeedsBothCountsInTheirRanges) {
    const test::Fuzzy fuzzy{.maxDifference = range(10, 15), .totalPixels = range(200, 300)};
    CHECK(test::equalWithin(fuzzy, 12, 250));
    CHECK(test::equalWithin(fuzzy, 10, 200));
    CHECK(test::equalWithin(fuzzy, 15, 300));
    CHECK(!test::equalWithin(fuzzy, 16, 250));
    CHECK(!test::equalWithin(fuzzy, 12, 301));
    CHECK(!test::equalWithin(fuzzy, 9, 250));
    CHECK(!test::equalWithin(fuzzy, 12, 199));
    CHECK(!test::equalWithin(fuzzy, 0, 0));
}

// A range from 0 also accepts none at all: no pixel differing, or no channel off.
TEST(fuzzyFromZeroAcceptsNone) {
    const test::Fuzzy fromZero{.maxDifference = range(0, 15), .totalPixels = range(0, 300)};
    CHECK(test::equalWithin(fromZero, 0, 0));
    const test::Fuzzy pixelsFromZero{.maxDifference = range(10, 15), .totalPixels = range(0, 300)};
    CHECK(test::equalWithin(pixelsFromZero, 0, 0));
    const test::Fuzzy channelsFromZero{.maxDifference = range(0, 15), .totalPixels = range(200, 300)};
    CHECK(test::equalWithin(channelsFromZero, 0, 0));
}
