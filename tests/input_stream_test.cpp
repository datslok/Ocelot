#include "test.h"

#include "html/input_stream.h"

#include <string>

// The tokenizer's input stream: newlines normalized across chunks, code points read whole, lookahead, positions,
// dropping consumed text.

namespace {

std::u16string consumeAll(html::InputStream& input) {
    std::u16string text;
    while (input.hasNext()) {
        text += static_cast<char16_t>(input.consume());
    }
    return text;
}

} // namespace

TEST(inputStreamNormalizesNewlines) {
    html::InputStream input;
    input.append(u"a\r\nb\rc\n\rd");
    CHECK(consumeAll(input) == u"a\nb\nc\n\nd");
}

TEST(inputStreamJoinsCrLfSplitAcrossChunks) {
    html::InputStream input;
    input.append(u"a\r");
    CHECK(consumeAll(input) == u"a\n");
    input.append(u"\nb\r");
    input.append(u"c");
    CHECK(consumeAll(input) == u"b\nc");
}

TEST(inputStreamWaitsForTheSecondHalfOfAPair) {
    html::InputStream input;
    input.append(u"\xD835");
    CHECK(!input.hasNext());
    input.append(u"\xDD6B");
    REQUIRE(input.hasNext());
    CHECK_EQUAL(input.consume(), U'\U0001D56B');
    CHECK(!input.hasNext());
}

TEST(inputStreamReadsALoneSurrogateOnceClosed) {
    html::InputStream input;
    input.append(u"\xD835");
    input.close();
    REQUIRE(input.hasNext());
    CHECK_EQUAL(input.consume(), char32_t{0xD835});
}

TEST(inputStreamLooksAhead) {
    html::InputStream input;
    input.append(u"DocType");
    CHECK(input.lookahead(u"DOCTYPE", true) == html::Lookahead::match);
    CHECK(input.lookahead(u"DOCTYPE", false) == html::Lookahead::mismatch);
    CHECK(input.lookahead(u"Dox", true) == html::Lookahead::mismatch);
    input.skip(3);
    CHECK_EQUAL(input.offset(), 3U);
    CHECK(input.lookahead(u"TYPE!", true) == html::Lookahead::needMore);
    input.close();
    CHECK(input.lookahead(u"TYPE!", true) == html::Lookahead::mismatch);
}

TEST(inputStreamCountsLinesAndColumnsInCodeUnits) {
    html::InputStream input;
    input.append(u"ab\n\U0001D56Bc\n");
    CHECK((input.positionOf(0) == html::SourcePosition{.line = 1, .column = 1}));
    CHECK((input.positionOf(2) == html::SourcePosition{.line = 1, .column = 3}));
    CHECK((input.positionOf(3) == html::SourcePosition{.line = 2, .column = 1}));
    // The pair is two columns, as html5lib counts.
    CHECK((input.positionOf(5) == html::SourcePosition{.line = 2, .column = 3}));
    CHECK((input.positionOf(7) == html::SourcePosition{.line = 3, .column = 1}));
}

TEST(inputStreamKeepsPositionsAfterDroppingText) {
    html::InputStream input;
    std::u16string text(5000, u'x');
    text[100] = u'\n';
    input.append(text + u"\nyz");
    while (input.offset() < 5001) {
        input.consume();
    }
    input.dropText(5001);
    CHECK_EQUAL(input.offset(), 5001U);
    CHECK((input.positionOf(5001) == html::SourcePosition{.line = 3, .column = 1}));
    CHECK((input.positionOf(5002) == html::SourcePosition{.line = 3, .column = 2}));
    CHECK_EQUAL(input.consume(), U'y');
}

TEST(inputStreamKeepsShortTextWhenAskedToDrop) {
    html::InputStream input;
    input.append(u"ab\ncd");
    input.skip(4);
    input.dropText(4);
    CHECK((input.positionOf(0) == html::SourcePosition{.line = 1, .column = 1}));
    CHECK((input.positionOf(4) == html::SourcePosition{.line = 2, .column = 2}));
}
