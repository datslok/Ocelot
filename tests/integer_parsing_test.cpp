#include "test.h"

#include "base/integer_parsing.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>

// The HTML spec's rules for parsing integers and non-negative integers: leading whitespace, a sign, the digits up to
// the first other character, and errors for nothing to read.

TEST(parseIntegerReadsDigitsAfterWhitespaceAndASign) {
    CHECK(base::parseInteger(u"42") == std::optional<std::int64_t>(42));
    CHECK(base::parseInteger(u" \t\n\f\r7") == std::optional<std::int64_t>(7));
    CHECK(base::parseInteger(u"-12") == std::optional<std::int64_t>(-12));
    CHECK(base::parseInteger(u"+3") == std::optional<std::int64_t>(3));
    // Step 8 stops at the first character that is not a digit.
    CHECK(base::parseInteger(u"5px") == std::optional<std::int64_t>(5));
    CHECK(base::parseInteger(u"007") == std::optional<std::int64_t>(7));
}

TEST(parseIntegerRefusesNothingToRead) {
    CHECK(!base::parseInteger(u"").has_value());
    CHECK(!base::parseInteger(u"   ").has_value());
    CHECK(!base::parseInteger(u"-").has_value());
    CHECK(!base::parseInteger(u"+").has_value());
    CHECK(!base::parseInteger(u"x1").has_value());
    CHECK(!base::parseInteger(u"- 1").has_value());
    // A non-breaking space is not ASCII whitespace.
    CHECK(!base::parseInteger(std::u16string{char16_t{0xA0}, u'1'}).has_value());
}

TEST(parseIntegerClampsPastItsRange) {
    constexpr std::int64_t limit = std::numeric_limits<std::int64_t>::max();
    CHECK(base::parseInteger(u"9223372036854775807") == std::optional<std::int64_t>(limit));
    CHECK(base::parseInteger(u"99999999999999999999999") == std::optional<std::int64_t>(limit));
    CHECK(base::parseInteger(u"-99999999999999999999999") == std::optional<std::int64_t>(-limit));
}

TEST(parseNonNegativeIntegerRefusesNegatives) {
    CHECK(base::parseNonNegativeInteger(u"0") == std::optional<std::int64_t>(0));
    CHECK(base::parseNonNegativeInteger(u" 4") == std::optional<std::int64_t>(4));
    CHECK(base::parseNonNegativeInteger(u"-0") == std::optional<std::int64_t>(0));
    CHECK(!base::parseNonNegativeInteger(u"-1").has_value());
    CHECK(!base::parseNonNegativeInteger(u"a").has_value());
}
