#include "font_dump.h"
#include "test.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// Kerning: the GPOS pair lookups and the kern table of the test fonts against fontTools' dumps.

namespace {

std::size_t pairCount(const test::FontDump& dump) {
    std::size_t count = 0;
    for (const auto& [index, lookup] : dump.kernLookups()) {
        count += lookup.pairs.size();
    }
    return count;
}

} // namespace

// The dump's kerning lines read back: DejaVu Sans kerns Latin with lookups 14 and 15 and every other script with 15,
// GDEF lists all but three glyphs, and the kern table holds as many pairs as GPOS.
TEST(kerningDumpReadsDejaVuSans) {
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    CHECK_EQUAL(dump.kernScripts().size(), 20u);
    CHECK(dump.kernScripts().at("latn") == (std::vector<std::uint16_t>{14, 15}));
    CHECK(dump.kernScripts().at("DFLT") == (std::vector<std::uint16_t>{15}));
    REQUIRE_EQUAL(dump.kernLookups().size(), 2u);
    CHECK_EQUAL(dump.kernLookups().at(14).type, 2);
    CHECK_EQUAL(pairCount(dump), 2727u);
    CHECK_EQUAL(dump.glyphClasses().size(), 6250u);
    REQUIRE_EQUAL(dump.kernSubtables().size(), 1u);
    CHECK_EQUAL(dump.kernSubtables()[0].coverage, 1);
    CHECK_EQUAL(dump.kernSubtables()[0].pairs.size(), 2727u);
    CHECK_EQUAL(dump.number("kern-table", "version"), 0);
}

// Ahem has neither GPOS, GDEF nor kern: no kerning lines at all.
TEST(kerningDumpReadsAhem) {
    const test::FontDump dump = test::readFontDump(test::ahem);
    CHECK(dump.kernScripts().empty());
    CHECK(dump.kernLookups().empty());
    CHECK(dump.glyphClasses().empty());
    CHECK(dump.kernSubtables().empty());
}
