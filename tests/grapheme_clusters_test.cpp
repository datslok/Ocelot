#include "test.h"

#include "text/grapheme_clusters.h"

// Which characters join the cluster before, as HarfBuzz decides: each rule, and the characters it leaves alone.

namespace {

bool continues(char32_t codePoint, char32_t previous = U'x', bool previousContinues = false) {
    return text::continuesCluster(codePoint, previous, previousContinues);
}

} // namespace

TEST(clusterMarksContinue) {
    CHECK(continues(0x0301)); // Mn
    CHECK(continues(0x0903)); // Mc
    CHECK(continues(0x20DD)); // Me
    CHECK(continues(0xFE0F)); // a variation selector, Mn
    CHECK(!continues(U'a'));
    CHECK(!continues(U'`'));
    CHECK(!continues(0x00E9)); // Ll
    CHECK(!continues(0x3000)); // Zs
    CHECK(!continues(0x02B0)); // Lm, no rule
    CHECK(!continues(0x200C)); // ZWNJ, kept apart
}

TEST(clusterJoinerSequencesContinue) {
    CHECK(continues(0x200D));
    CHECK(continues(0x1F469, 0x200D));
    CHECK(continues(0x00A9, 0x200D));
    CHECK(!continues(0x1F469, U'x'));
    CHECK(!continues(U'y', 0x200D));
    CHECK(continues(0x1F3FD, 0x1F44D));
}

// Regional indicators pair up: the second of a pair continues, a third starts again.
TEST(clusterFlagsPairUp) {
    CHECK(!continues(0x1F1EB, U' '));
    CHECK(continues(0x1F1F7, 0x1F1EB, false));
    CHECK(!continues(0x1F1E9, 0x1F1F7, true));
}

TEST(clusterTagsAndSoundMarksContinue) {
    CHECK(continues(0xE0067, 0x1F3F4));
    CHECK(continues(0xE007F, 0xE0062, true));
    CHECK(continues(0xFF9E, 0xFF76));
    CHECK(continues(0xFF9F, 0xFF76));
    CHECK(!continues(0xE0001)); // LANGUAGE TAG, outside the range
}
