#include "test.h"
#include "token_lines.h"

#include "html/tokenizer.h"

#include <string>
#include <vector>

// The tokenizer beyond html5lib's tests: the same tokens whatever the chunks, waiting for input, the order tokens
// leave in, duplicate attributes, the end of file, token reuse and error positions far into the input.

namespace {

// Pages that cross every substep-1 state's lookahead and many of its transitions.
const std::vector<std::u16string> samples = {
    u"<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\" 'http://www.w3.org/TR/html4/strict.dtd'>",
    u"<!doctype html system \"about:legacy-compat\">text",
    u"a<b c=d e='f' g=\"h\" i>j</b><br/>\r\nk",
    u"<!-- one --><!----><!--a-b--c--!><!--<!-- x --><!---->",
    u"<?xml-stylesheet x?><?target data?\?><?1x?></ x><!x><![CDATA[y]]>",
    u"<p a=1 a=2 B=3>\U0001D56B\xD800\xFDD0\x01</p>",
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
