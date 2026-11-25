#include "test.h"

#include <cstdint>
#include <stdexcept>
#include <string>

// The framework's own tests: each runs a small body through the framework and checks what it recorded. The checks
// out here use CHECK and REQUIRE only, never CHECK_EQUAL: a test of CHECK_EQUAL must not rely on CHECK_EQUAL working.

namespace {

test::Outcome runBody(test::TestFunction body) {
    return test::runTest({.name = "body", .function = body, .file = __FILE__, .line = __LINE__});
}

bool anyFailureContains(const test::Outcome& outcome, std::string_view text) {
    for (const std::string& failure : outcome.failures) {
        if (failure.contains(text)) {
            return true;
        }
    }
    return false;
}

struct Unprintable {
    int value;
    bool operator==(const Unprintable&) const = default;
};

} // namespace

TEST(passingChecksRecordNothing) {
    test::Outcome outcome = runBody([] {
        CHECK(true);
        CHECK_EQUAL(2, 2);
    });
    CHECK(outcome.failures.empty());
}

TEST(eachFailedCheckIsRecordedAndTheTestGoesOn) {
    test::Outcome outcome = runBody([] {
        CHECK_EQUAL(1, 2);
        CHECK(false);
        CHECK_EQUAL(3, 4);
    });
    CHECK(outcome.failures.size() == 3);
}

TEST(aFailureShowsWhereWhatAndBothValues) {
    test::Outcome outcome = runBody([] { CHECK_EQUAL(1 + 1, 3); });
    REQUIRE(outcome.failures.size() == 1);
    CHECK(outcome.failures[0].starts_with("tests/framework_test.cpp:"));
    CHECK(outcome.failures[0].contains("CHECK_EQUAL(1 + 1, 3) failed: 2 != 3"));
}

TEST(aFailedRequireStopsOnlyItsTest) {
    test::Outcome outcome = runBody([] {
        REQUIRE(false);
        CHECK(false);
    });
    CHECK(outcome.failures.size() == 1);
}

TEST(anExceptionIsAFailureNotACrash) {
    test::Outcome outcome = runBody([] { throw std::runtime_error("boom"); });
    REQUIRE(outcome.failures.size() == 1);
    CHECK(anyFailureContains(outcome, "threw: boom"));
}

TEST(integersOfMixedSignsCompareByValue) {
    test::Outcome outcome = runBody([] {
        CHECK_EQUAL(std::size_t{1}, 1);
        CHECK_EQUAL(-1, UINT32_MAX);
    });
    CHECK(outcome.failures.size() == 1);
}

TEST(cStringsCompareAsText) {
    test::Outcome outcome = runBody([] {
        std::string text = "same";
        CHECK_EQUAL(text.c_str(), "same");
        CHECK_EQUAL(text, "same");
    });
    CHECK(outcome.failures.empty());
}

TEST(textIsQuotedAndCodePointsPrintAsUPlus) {
    test::Outcome outcome = runBody([] {
        CHECK_EQUAL(std::string("a\n"), std::string("a"));
        CHECK_EQUAL(U'\u00E9', U'e');
    });
    CHECK(anyFailureContains(outcome, R"("a\n" != "a")"));
    CHECK(anyFailureContains(outcome, "U+00E9 != U+0065"));
}

TEST(codePointStringsPrintAsUPlusLists) {
    test::Outcome outcome = runBody([] { CHECK_EQUAL(std::u32string(U"a\uFFFD"), std::u32string(U"")); });
    CHECK(anyFailureContains(outcome, "[U+0061 U+FFFD] != []"));
}

TEST(valuesWithNoFormatterStillCompare) {
    test::Outcome outcome = runBody([] { CHECK_EQUAL(Unprintable{1}, Unprintable{2}); });
    CHECK(anyFailureContains(outcome, "(no printable form) != (no printable form)"));
}
