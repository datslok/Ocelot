#include "test.h"

#include "html/named_character_reference_matcher.h"

#include <string_view>

// The named character reference table and its matcher: every name found as itself, the longest name kept while longer
// ones may follow, values of one and two code units.

namespace {

// Feeds each character of text; false as soon as one is refused.
bool feed(html::NamedCharacterReferenceMatcher& matcher, std::string_view text) {
    for (const char character : text) {
        if (!matcher.advance(static_cast<unsigned char>(character))) {
            return false;
        }
    }
    return true;
}

std::string_view matchedName(const html::NamedCharacterReferenceMatcher& matcher) {
    return matcher.match() == nullptr ? std::string_view("(none)") : html::nameOf(*matcher.match());
}

} // namespace

TEST(namedCharacterReferenceTableHas2231Names) {
    CHECK_EQUAL(html::namedCharacterReferenceCount, 2231U);
}

TEST(namedCharacterReferenceTableIsSortedByBytes) {
    for (std::size_t index = 1; index < html::namedCharacterReferenceCount; ++index) {
        CHECK(html::nameOf(html::namedCharacterReferences[index - 1]) <
              html::nameOf(html::namedCharacterReferences[index]));
    }
}

TEST(namedCharacterReferenceMatcherFindsEveryNameAsItself) {
    html::NamedCharacterReferenceMatcher matcher;
    for (const html::NamedCharacterReference& reference : html::namedCharacterReferences) {
        matcher.reset();
        REQUIRE(feed(matcher, html::nameOf(reference)));
        CHECK_EQUAL(matchedName(matcher), html::nameOf(reference));
    }
}

TEST(namedCharacterReferenceMatcherKeepsTheLongestName) {
    html::NamedCharacterReferenceMatcher matcher;
    REQUIRE(feed(matcher, "not"));
    CHECK_EQUAL(matchedName(matcher), "not");
    // "noti" starts "notin;", so reading goes on with "not" kept.
    REQUIRE(feed(matcher, "in"));
    CHECK_EQUAL(matchedName(matcher), "not");
    REQUIRE(feed(matcher, ";"));
    CHECK_EQUAL(matchedName(matcher), "notin;");
    CHECK(!matcher.advance(U'x'));
    CHECK_EQUAL(matchedName(matcher), "notin;");
}

TEST(namedCharacterReferenceMatcherRefusesWhatNoNameContinues) {
    html::NamedCharacterReferenceMatcher matcher;
    REQUIRE(matcher.advance(U'z'));
    CHECK(!matcher.advance(U'z'));
    CHECK_EQUAL(matchedName(matcher), "(none)");
    // The refusal changed nothing: "zwj;" can still be read.
    REQUIRE(feed(matcher, "wj;"));
    CHECK_EQUAL(matchedName(matcher), "zwj;");
}

TEST(namedCharacterReferenceMatcherRefusesPastAscii) {
    html::NamedCharacterReferenceMatcher matcher;
    CHECK(!matcher.advance(char32_t{0xE9}));
    CHECK(!matcher.advance(U'\U0001D504'));
}

TEST(namedCharacterReferenceValuesAreOneOrTwoUnits) {
    html::NamedCharacterReferenceMatcher matcher;
    REQUIRE(feed(matcher, "amp;"));
    REQUIRE(matcher.match() != nullptr);
    CHECK_EQUAL(matcher.match()->value[0], u'&');
    CHECK_EQUAL(matcher.match()->value[1], char16_t{0});
    matcher.reset();
    REQUIRE(feed(matcher, "Afr;"));
    REQUIRE(matcher.match() != nullptr);
    CHECK_EQUAL(matcher.match()->value[0], char16_t{0xD835});
    CHECK_EQUAL(matcher.match()->value[1], char16_t{0xDD04});
    matcher.reset();
    REQUIRE(feed(matcher, "nvlt;"));
    REQUIRE(matcher.match() != nullptr);
    CHECK_EQUAL(matcher.match()->value[0], u'<');
    CHECK_EQUAL(matcher.match()->value[1], char16_t{0x20D2});
}
