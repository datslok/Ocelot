#include "test.h"
#include "token_lines.h"

#include "html/tokenizer.h"

#include <string>
#include <vector>

// The tokenizer beyond html5lib's tests: the same tokens whatever the chunks, waiting for input, the order tokens
// leave in, duplicate attributes, the end of file, token reuse, error positions far into the input, the last start
// tag, a script inside an escaped comment and a CDATA section.

namespace {

// Pages that cross every state's lookahead, the character references' going back, and many transitions.
const std::vector<std::u16string> samples = {
    u"<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\" 'http://www.w3.org/TR/html4/strict.dtd'>",
    u"<!doctype html system \"about:legacy-compat\">text",
    u"a<b c=d e='f' g=\"h\" i>j</b><br/>\r\nk",
    u"<!-- one --><!----><!--a-b--c--!><!--<!-- x --><!---->",
    u"<?xml-stylesheet x?><?target data?\?><?1x?></ x><!x><![CDATA[y]]>",
    u"<p a=1 a=2 B=3>\U0001D56B\xD800\xFDD0\x01</p>",
    u"a&amp;b&notit;c&notin;d&AMP&zz;&;&#x41;&#65&#0;&#x;&#xFFFFFFFFFF;&#x80;&CounterClockwiseContourIntegral;",
    u"<a href='?a=1&amp=2&not;x&notx&ampx' b=\"&lt\" c=&gt=>&nota",
};

std::vector<std::string> linesOf(const test::TokenizerRun& run) {
    std::vector<std::string> lines = run.tokens;
    lines.insert(lines.end(), run.errors.begin(), run.errors.end());
    return lines;
}

} // namespace

TEST(tokenizerGivesTheSameTokensWhateverTheChunks) {
    for (const std::u16string& sample : samples) {
        const std::vector<std::string> whole = linesOf(test::tokenizeText(sample));
        for (std::size_t pieceLength = 1; pieceLength <= 4; ++pieceLength) {
            CHECK(linesOf(test::tokenizeText(sample, pieceLength)) == whole);
        }
    }
}

TEST(tokenizerWaitsForTheRestOfATag) {
    html::Tokenizer tokenizer;
    tokenizer.appendInput(u"ab<di");
    const html::Token* text = tokenizer.nextToken();
    REQUIRE(text != nullptr);
    CHECK(text->type == html::TokenType::character);
    CHECK(text->data == u"ab");
    CHECK(tokenizer.nextToken() == nullptr);
    tokenizer.appendInput(u"v>");
    const html::Token* tag = tokenizer.nextToken();
    REQUIRE(tag != nullptr);
    CHECK(tag->type == html::TokenType::startTag);
    CHECK(tag->name == u"div");
}

TEST(tokenizerHandsOutTextBeforeTheTagAfterIt) {
    const test::TokenizerRun run = test::tokenizeText(u"x<a>y");
    const std::vector<std::string> expected = {"token Character \"x\"", "token StartTag \"a\" 0",
                                               "token Character \"y\""};
    CHECK(run.tokens == expected);
}

TEST(tokenizerDropsDuplicateAttributesButReadsTheirValues) {
    const test::TokenizerRun run = test::tokenizeText(u"<a x=1 y=2 x=\"3\" z>");
    CHECK(run.tokens == std::vector<std::string>{"token StartTag \"a\" 0 \"x\" \"1\" \"y\" \"2\" \"z\" \"\""});
    CHECK(run.errors == std::vector<std::string>{"error duplicate-attribute 1 13"});
}

// html5lib has no test of these: the xml targets, in any case, and a character no target may hold become bogus
// comments starting with "?".
TEST(tokenizerTurnsDisallowedProcessingInstructionsIntoComments) {
    const test::TokenizerRun run = test::tokenizeText(u"<?xml version=\"1.0\"?><?XML-Stylesheet x?><?a.b?><?ok?>");
    const std::vector<std::string> expected = {"token Comment \"?xml version=\\u00221.0\\u0022?\"",
                                               "token Comment \"?XML-Stylesheet x?\"", "token Comment \"?a.b?\"",
                                               "token ProcessingInstruction \"ok\" \"\""};
    CHECK(run.tokens == expected);
    const std::vector<std::string> errors = {"error disallowed-processing-instruction-target 1 6",
                                             "error disallowed-processing-instruction-target 1 38",
                                             "error invalid-processing-instruction-target 1 45"};
    CHECK(run.errors == errors);
}

TEST(tokenizerRepeatsTheEndOfFile) {
    html::Tokenizer tokenizer;
    tokenizer.closeInput();
    for (int call = 0; call < 3; ++call) {
        const html::Token* token = tokenizer.nextToken();
        REQUIRE(token != nullptr);
        CHECK(token->type == html::TokenType::endOfFile);
    }
}

TEST(tokenizerStartsEachTokenAfresh) {
    html::Tokenizer tokenizer;
    tokenizer.appendInput(u"<a x=\"1\"/><b>");
    tokenizer.closeInput();
    const html::Token* first = tokenizer.nextToken();
    REQUIRE(first != nullptr);
    CHECK(first->selfClosing);
    CHECK_EQUAL(first->attributes.size(), 1U);
    const html::Token* second = tokenizer.nextToken();
    REQUIRE(second != nullptr);
    CHECK(second->name == u"b");
    CHECK(!second->selfClosing);
    CHECK(second->attributes.empty());
}

// html5lib's hexadecimal references without ";" all end the input, where the current and the next character are the
// same place: here a character follows, which is reconsumed and is where the error sits.
TEST(tokenizerEndsAHexadecimalReferenceWithoutASemicolon) {
    const test::TokenizerRun run = test::tokenizeText(u"&#x41x&#X6a<");
    const std::vector<std::string> expected = {"token Character \"Axj<\""};
    CHECK(run.tokens == expected);
    const std::vector<std::string> errors = {"error missing-semicolon-after-character-reference 1 6",
                                             "error missing-semicolon-after-character-reference 1 12",
                                             "error eof-before-tag-name 1 13"};
    CHECK(run.errors == errors);
}

// A name read where consumed text is dropped (every 4096 units), one unit at a time: "&notit;" reads "noti" before
// going back to just after "not", so the text from the name's start must outlive the drop.
TEST(tokenizerKeepsANameBeingReadWhenTextIsDropped) {
    for (std::size_t before = 8180; before < 8200; ++before) {
        const std::u16string text = std::u16string(before, u'x') + u"&notit;";
        const test::TokenizerRun run = test::tokenizeText(text, 1);
        CHECK(run.tokens == std::vector<std::string>{"token Character \"" + std::string(before, 'x') + "\\u00ACit;\""});
    }
}

TEST(tokenizerPlacesErrorsFarIntoTheInput) {
    // Past the input stream's drop threshold, so the text before the error has been dropped.
    std::u16string text;
    for (int line = 0; line < 2000; ++line) {
        text += u"<p>abc\n";
    }
    text += u"  <>";
    const test::TokenizerRun run = test::tokenizeText(text, 100);
    CHECK(run.errors == std::vector<std::string>{"error invalid-first-character-of-tag-name 2001 4"});
}

TEST(tokenizerRunsWithoutAnErrorReporter) {
    html::Tokenizer tokenizer;
    tokenizer.appendInput(u"<>\x01</ x>");
    tokenizer.closeInput();
    std::size_t tokens = 0;
    while (tokenizer.nextToken()->type != html::TokenType::endOfFile) {
        ++tokens;
    }
    CHECK_EQUAL(tokens, 2U);
}

// The tree builder's switch after <title>: the start tag this tokenizer emitted is the one RCDATA ends at, and other
// end tags inside are text (html5lib's tests start in RCDATA and never emit a start tag first).
TEST(tokenizerEndsRcdataAtTheLastStartTagItEmitted) {
    html::Tokenizer tokenizer;
    tokenizer.appendInput(u"<title>a</b></TITLE>");
    tokenizer.closeInput();
    const html::Token* start = tokenizer.nextToken();
    REQUIRE(start != nullptr);
    CHECK(start->type == html::TokenType::startTag);
    tokenizer.switchTo(html::State::rcdata);
    const html::Token* text = tokenizer.nextToken();
    REQUIRE(text != nullptr);
    CHECK(text->data == u"a</b>");
    const html::Token* end = tokenizer.nextToken();
    REQUIRE(end != nullptr);
    CHECK(end->type == html::TokenType::endTag);
    CHECK(end->name == u"title");
}

// The tree builder's switch after <script>: inside <!--<script> a </script> stays text, and the next one ends the
// script (the double-escaped states).
TEST(tokenizerKeepsAScriptInsideAnEscapedCommentAsText) {
    html::Tokenizer tokenizer;
    tokenizer.appendInput(u"<script><!--<script></script>x</script>");
    tokenizer.closeInput();
    const html::Token* start = tokenizer.nextToken();
    REQUIRE(start != nullptr);
    CHECK(start->type == html::TokenType::startTag);
    tokenizer.switchTo(html::State::scriptData);
    const html::Token* text = tokenizer.nextToken();
    REQUIRE(text != nullptr);
    CHECK(text->data == u"<!--<script></script>x");
    const html::Token* end = tokenizer.nextToken();
    REQUIRE(end != nullptr);
    CHECK(end->type == html::TokenType::endTag);
    CHECK(end->name == u"script");
}

// Two escaped-comment cases html5lib's tests miss: <!--> closes at once, so the end of file after it is no error, and
// the name that double-escapes is matched in any case.
TEST(tokenizerClosesAnEmptyEscapedComment) {
    const test::TokenizerStart start = {.state = html::State::scriptData, .lastStartTagName = u"script"};
    const test::TokenizerRun run = test::tokenizeText(u"<!-->x", 0, start);
    const std::vector<std::string> expected = {"token Character \"<!-->x\""};
    CHECK(run.tokens == expected);
    CHECK(run.errors.empty());
}

TEST(tokenizerDoubleEscapesScriptInAnyCase) {
    const test::TokenizerStart start = {.state = html::State::scriptData, .lastStartTagName = u"script"};
    const test::TokenizerRun run = test::tokenizeText(u"<!--<SCRIPT></script>x</script>", 0, start);
    const std::vector<std::string> expected = {"token Character \"<!--<SCRIPT></script>x\"", "token EndTag \"script\""};
    CHECK(run.tokens == expected);
}

// In foreign content the tree builder allows CDATA sections between tokens (html5lib's tests start inside one, or
// never allow it): <![CDATA[ then opens one, whose text runs to ]]> with no error, brackets that do not end it kept.
TEST(tokenizerOpensACdataSectionWhenTheTreeBuilderAllowsIt) {
    html::Tokenizer tokenizer;
    std::size_t errors = 0;
    tokenizer.setErrorReporter([&](html::ParseError, html::SourcePosition) { ++errors; });
    tokenizer.appendInput(u"<svg><![CDATA[a<b>]]]x]]>c");
    tokenizer.closeInput();
    const html::Token* start = tokenizer.nextToken();
    REQUIRE(start != nullptr);
    CHECK(start->type == html::TokenType::startTag);
    tokenizer.setCdataAllowed(true);
    const html::Token* text = tokenizer.nextToken();
    REQUIRE(text != nullptr);
    CHECK(text->type == html::TokenType::character);
    CHECK(text->data == u"a<b>]]]xc");
    CHECK_EQUAL(errors, 0U);
}
