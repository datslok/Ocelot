#include "css_token_lines.h"
#include "test.h"

#include "css/token_stream.h"

#include <stdexcept>
#include <string>

// The parser's token stream (https://drafts.csswg.org/css-syntax-3/#css-token-stream) over the tokenizer: its
// operations, marks as a stack, and the next token kept right across rewinds.

namespace {

std::string next(css::TokenStream& stream) {
    return test::tokenLine(stream.tokenizer(), stream.nextToken());
}

std::string consume(css::TokenStream& stream) {
    const css::Token token = stream.consumeToken();
    return test::tokenLine(stream.tokenizer(), token);
}

} // namespace

TEST(cssTokenStreamNextTokenStays) {
    css::TokenStream stream(u"a b");
    CHECK_EQUAL(next(stream), std::string("ident \"a\""));
    CHECK_EQUAL(next(stream), std::string("ident \"a\""));
    CHECK_EQUAL(consume(stream), std::string("ident \"a\""));
    CHECK_EQUAL(consume(stream), std::string("whitespace"));
    CHECK_EQUAL(next(stream), std::string("ident \"b\""));
}

TEST(cssTokenStreamIndexIsAfterTheLastConsumedToken) {
    css::TokenStream stream(u"ab /**/ c");
    CHECK_EQUAL(stream.index(), 0U);
    stream.consumeToken();
    CHECK_EQUAL(stream.index(), 2U);
    stream.consumeToken();
    CHECK_EQUAL(stream.index(), 3U);
}

TEST(cssTokenStreamEmptyOnlyAtTheEnd) {
    css::TokenStream stream(u"a");
    CHECK(!stream.empty());
    stream.consumeToken();
    CHECK(stream.empty());
}

TEST(cssTokenStreamEndOfFileRepeats) {
    css::TokenStream stream(u"a");
    stream.discardToken();
    CHECK_EQUAL(consume(stream), std::string("end of file"));
    stream.discardToken();
    CHECK_EQUAL(consume(stream), std::string("end of file"));
    CHECK_EQUAL(stream.index(), 1U);
}

TEST(cssTokenStreamDiscardTokenMovesOn) {
    css::TokenStream stream(u"a,b");
    stream.discardToken();
    CHECK_EQUAL(next(stream), std::string("comma"));
}

TEST(cssTokenStreamRestoreAMarkReturns) {
    css::TokenStream stream(u"a,b");
    stream.mark();
    stream.consumeToken();
    stream.consumeToken();
    CHECK_EQUAL(next(stream), std::string("ident \"b\""));
    stream.restoreMark();
    CHECK_EQUAL(next(stream), std::string("ident \"a\""));
    CHECK_EQUAL(stream.index(), 0U);
}

TEST(cssTokenStreamRestoreAfterOneTokenReturns) {
    // The common rewind: one token read, then the mark restored, with the token still the stream's last read.
    css::TokenStream stream(u"a,b");
    stream.discardToken();
    stream.mark();
    CHECK_EQUAL(consume(stream), std::string("comma"));
    stream.restoreMark();
    CHECK_EQUAL(consume(stream), std::string("comma"));
    CHECK_EQUAL(next(stream), std::string("ident \"b\""));
}

TEST(cssTokenStreamMarksAreAStack) {
    css::TokenStream stream(u"a,b;c");
    stream.mark();
    stream.consumeToken();
    stream.mark();
    stream.consumeToken();
    stream.consumeToken();
    stream.restoreMark();
    CHECK_EQUAL(next(stream), std::string("comma"));
    stream.restoreMark();
    CHECK_EQUAL(next(stream), std::string("ident \"a\""));
}

TEST(cssTokenStreamDiscardAMarkKeepsTheIndex) {
    css::TokenStream stream(u"a,b;c");
    stream.mark();
    stream.consumeToken();
    stream.mark();
    stream.consumeToken();
    stream.discardMark();
    CHECK_EQUAL(next(stream), std::string("ident \"b\""));
    stream.restoreMark();
    CHECK_EQUAL(next(stream), std::string("ident \"a\""));
}

TEST(cssTokenStreamRestoreWithoutAMarkThrows) {
    css::TokenStream stream(u"a");
    bool refused = false;
    try {
        stream.restoreMark();
    } catch (const std::logic_error&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(cssTokenStreamDiscardWithoutAMarkThrows) {
    css::TokenStream stream(u"a");
    bool refused = false;
    try {
        stream.discardMark();
    } catch (const std::logic_error&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(cssTokenStreamDiscardWhitespace) {
    css::TokenStream stream(u"a  /**/ \n b");
    stream.discardWhitespace();
    CHECK_EQUAL(consume(stream), std::string("ident \"a\""));
    stream.discardWhitespace();
    CHECK_EQUAL(next(stream), std::string("ident \"b\""));
}

TEST(cssTokenStreamUnicodeRangesPassedOn) {
    css::TokenStream stream(u"u+1-2", css::UnicodeRanges::allowed);
    CHECK_EQUAL(consume(stream), std::string("unicode-range 1 2"));
}
