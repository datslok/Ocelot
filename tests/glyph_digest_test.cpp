#include "test.h"

#include "text/glyph_digest.h"

#include <cstdint>
#include <random>
#include <set>

// The glyph digest: never a false no, over glyphs and ranges at random; the false yes its three masks allow; ranges'
// edges, a mask going full, joining digests and whether two may share a glyph.

namespace {

// Glyph ids at random, the same each run: mt19937's output is fixed by the standard, unlike its distributions.
std::uint16_t randomGlyph(std::mt19937& random, std::uint16_t below) {
    return static_cast<std::uint16_t>(random() % below);
}

} // namespace

TEST(glyphDigestEmptyHasNothing) {
    const text::GlyphDigest digest;
    for (std::uint32_t glyph = 0; glyph <= 0xFFFF; ++glyph) {
        REQUIRE(!digest.mayHave(static_cast<std::uint16_t>(glyph)));
    }
}

TEST(glyphDigestFullHasEverything) {
    const text::GlyphDigest digest = text::GlyphDigest::full();
    for (std::uint32_t glyph = 0; glyph <= 0xFFFF; ++glyph) {
        REQUIRE(digest.mayHave(static_cast<std::uint16_t>(glyph)));
    }
}

// Glyph 0 sets bit 0 of each mask. Glyph 1 (bit 1 at shift 0) and 16 (bit 1 at shift 4) are told apart; 4096 is 0
// in all three places (4096, 256 and 64, each a multiple of 64), so it may be in: the false yes a digest allows.
TEST(glyphDigestFalseYesOnlyWhenAllThreeBitsAgree) {
    text::GlyphDigest digest;
    digest.add(0);
    CHECK(digest.mayHave(0));
    CHECK(!digest.mayHave(1));
    CHECK(!digest.mayHave(16));
    CHECK(!digest.mayHave(64));
    CHECK(digest.mayHave(4096));
}

// Never a false no: every glyph added, alone or in a range, may be in, over many sets drawn at random, small and
// large, close together and spread out.
TEST(glyphDigestNeverSaysNoToAGlyphItHas) {
    std::mt19937 random(12345);
    for (int round = 0; round < 2000; ++round) {
        const std::uint16_t spread = round % 2 == 0 ? 300 : 65535;
        text::GlyphDigest digest;
        std::set<std::uint16_t> added;
        const int count = 1 + static_cast<int>(random() % 20);
        for (int index = 0; index < count; ++index) {
            const std::uint16_t first = randomGlyph(random, spread);
            if (random() % 2 == 0) {
                digest.add(first);
                added.insert(first);
                continue;
            }
            const std::uint16_t length = randomGlyph(random, round % 3 == 0 ? 200 : 20);
            const std::uint16_t last = first + length > 0xFFFF ? 0xFFFF : static_cast<std::uint16_t>(first + length);
            digest.addRange(first, last);
            for (std::uint32_t glyph = first; glyph <= last; ++glyph) {
                added.insert(static_cast<std::uint16_t>(glyph));
            }
        }
        for (std::uint16_t glyph : added) {
            REQUIRE(digest.mayHave(glyph));
        }
    }
}

// A narrow range: both ends in, the glyph before and after out.
TEST(glyphDigestRangeEdges) {
    text::GlyphDigest digest;
    digest.addRange(100, 110);
    for (std::uint16_t glyph = 100; glyph <= 110; ++glyph) {
        CHECK(digest.mayHave(glyph));
    }
    CHECK(!digest.mayHave(99));
    CHECK(!digest.mayHave(111));
}

// One glyph as a range is that glyph alone; a range to the last glyph id reaches it.
TEST(glyphDigestRangeOfOneAndToTheEnd) {
    text::GlyphDigest one;
    one.addRange(37, 37);
    CHECK(one.mayHave(37));
    CHECK(!one.mayHave(36));
    CHECK(!one.mayHave(38));
    text::GlyphDigest end;
    end.addRange(0xFFF0, 0xFFFF);
    CHECK(end.mayHave(0xFFFF));
    CHECK(end.mayHave(0xFFF0));
    CHECK(!end.mayHave(0xFFEF));
}

// A range of 64 glyphs fills the shift-0 mask; the shift-4 mask still tells 0 to 63 from 64 to 79 (places 0 to 3
// against 4), so glyph 70 is out. One more glyph, 0 to 64, reaches place 4 and lets 70 in.
TEST(glyphDigestWideRangeFillsAMask) {
    text::GlyphDigest digest;
    digest.addRange(0, 63);
    CHECK(digest.mayHave(63));
    CHECK(!digest.mayHave(70));
    digest.addRange(64, 64);
    CHECK(digest.mayHave(70));
}

TEST(glyphDigestUniteHasBoth) {
    text::GlyphDigest first;
    first.add(5);
    text::GlyphDigest second;
    second.add(900);
    first.unite(second);
    CHECK(first.mayHave(5));
    CHECK(first.mayHave(900));
    CHECK(!first.mayHave(6));
}

// Two digests sharing no glyph and told apart; sharing one; empty against anything; full against any non-empty.
TEST(glyphDigestMayIntersect) {
    text::GlyphDigest one;
    one.add(1);
    text::GlyphDigest two;
    two.add(2);
    CHECK(!one.mayIntersect(two));
    text::GlyphDigest oneAndThree;
    oneAndThree.add(1);
    oneAndThree.add(3);
    CHECK(one.mayIntersect(oneAndThree));
    CHECK(oneAndThree.mayIntersect(one));
    const text::GlyphDigest empty;
    CHECK(!empty.mayIntersect(text::GlyphDigest::full()));
    CHECK(text::GlyphDigest::full().mayIntersect(two));
}

// Glyphs 0 and 1024 share their bits at shifts 0 and 4 (1024 and 64 are multiples of 64) and differ only at shift 6
// (places 0 and 16): one mask telling them apart is enough, for a glyph and for a digest.
TEST(glyphDigestOneMaskTellsApart) {
    text::GlyphDigest zero;
    zero.add(0);
    text::GlyphDigest other;
    other.add(1024);
    CHECK(!zero.mayHave(1024));
    CHECK(!zero.mayIntersect(other));
}
