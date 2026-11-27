#include "file_names.h"
#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/character_map.h"
#include "text/character_map_cache.h"
#include "text/font.h"

#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <utility>
#include <vector>

// cmap: characters to glyphs. Every subtable of formats 4 and 12 in the test fonts checked at every code point
// against fontTools' dumps; the subtable the spec prefers; then each format's paths and each refusal, by hand; then
// the shaper's cache in front of it, against the map itself in every system face.

namespace {

constexpr char32_t lastCodePoint = 0x10FFFF;

// A font of 100 glyphs with this cmap, so tests can map to glyphs past the minimal font's two.
std::vector<std::uint8_t> fontWithCmap(const std::vector<test::CmapRecord>& records) {
    auto tables = test::withTable(test::minimalFont(), test::maxpTable({.numGlyphs = 100}));
    return test::fontFile(test::withTable(tables, test::cmapTable(records)));
}

// "opened", or the name of the error the font's preferred cmap was refused with.
std::string cmapResult(const std::vector<std::uint8_t>& bytes) {
    const auto font = text::openFont(base::ByteView(bytes));
    if (!font) {
        return std::string("font refused: ") + std::string(text::nameOf(font.error()));
    }
    const auto characterMap = text::readCharacterMap(*font);
    return characterMap ? "read" : std::string(text::nameOf(characterMap.error()));
}

std::string cmapResult(const std::vector<test::CmapRecord>& records) {
    return cmapResult(fontWithCmap(records));
}

// The glyph for each code point, through the font's preferred cmap; the map must read.
// The font's preferred cmap; the font must open and its cmap read.
text::CharacterMap preferredMap(const std::vector<std::uint8_t>& bytes) {
    const auto font = text::openFont(base::ByteView(bytes));
    if (!font) {
        throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
    }
    const auto map = text::readCharacterMap(*font);
    if (!map) {
        throw std::runtime_error(std::format("cmap refused: {}", text::nameOf(map.error())));
    }
    return *map;
}

// A font and its preferred cmap, kept together, as the map views the font's bytes. Not copyable: a copy's map would
// view the other's bytes.
class MappedFont {
public:
    explicit MappedFont(std::vector<std::uint8_t> fontBytes) : bytes(std::move(fontBytes)), map(preferredMap(bytes)) {}
    MappedFont(const MappedFont&) = delete;
    MappedFont& operator=(const MappedFont&) = delete;

    std::uint16_t glyphFor(char32_t codePoint) const {
        return map.glyphFor(codePoint);
    }

    const text::CharacterMap& characterMap() const {
        return map;
    }

private:
    std::vector<std::uint8_t> bytes;
    text::CharacterMap map;
};

MappedFont mapped(const std::vector<test::CmapRecord>& records) {
    return MappedFont(fontWithCmap(records));
}

// Every code point, U+0000 to U+10FFFF, against the dump: its glyph, or 0 where the dump maps nothing. One check of
// the count and the first wrong code point, not a million checks.
void checkEveryCodePoint(const text::CharacterMap& map, const std::vector<test::DumpedMapping>& expected) {
    std::map<char32_t, std::uint16_t> glyphs;
    for (const test::DumpedMapping& mapping : expected) {
        glyphs[mapping.codePoint] = mapping.glyph;
    }
    int wrong = 0;
    std::string first;
    for (char32_t codePoint = 0; codePoint <= lastCodePoint; ++codePoint) {
        const auto found = glyphs.find(codePoint);
        const std::uint16_t want = found == glyphs.end() ? 0 : found->second;
        const std::uint16_t got = map.glyphFor(codePoint);
        if (got != want && wrong++ == 0) {
            first = std::format("U+{:04X} gave {}, not {}", static_cast<std::uint32_t>(codePoint), got, want);
        }
    }
    CHECK_EQUAL(wrong, 0);
    CHECK_EQUAL(first, std::string());
}

// Each subtable of a format we read, whether or not the font would pick it; and that some were checked.
void checkEverySubtable(const test::TestFont& testFont, int expectedSubtables) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(testFont);
    const test::FontDump dump = test::readFontDump(testFont);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    int checked = 0;
    for (const test::DumpedSubtable& subtable : dump.cmapSubtables()) {
        if (subtable.format != 4 && subtable.format != 12) {
            continue;
        }
        const auto map = text::readCmapSubtable(*font, subtable.platformID, subtable.encodingID);
        REQUIRE(map.has_value());
        CHECK_EQUAL(map->format(), subtable.format);
        checkEveryCodePoint(*map, dump.cmapMappings(subtable.platformID, subtable.encodingID));
        ++checked;
    }
    CHECK_EQUAL(checked, expectedSubtables);
}

// The encoding the font's preferred cmap comes from, as "platform/encoding format".
std::string preferredOf(const std::vector<std::uint8_t>& bytes) {
    const auto font = text::openFont(base::ByteView(bytes));
    if (!font) {
        return "font refused";
    }
    const auto map = text::readCharacterMap(*font);
    if (!map) {
        return std::string(text::nameOf(map.error()));
    }
    return std::format("{}/{} format {}", map->platformID(), map->encodingID(), map->format());
}

const std::vector<std::uint8_t> letterA = test::format4Subtable({
    {.startCode = 0x41, .endCode = 0x41, .idDelta = -0x40},
    {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
});
const std::vector<std::uint8_t> letterAWide = test::format12Subtable({{0x41, 0x41, 2}});

} // namespace

// Ahem: (0, 3) and (3, 1), both format 4.
TEST(characterMapAhemEverySubtable) {
    checkEverySubtable(test::ahem, 2);
}

// DejaVu Sans: (0, 3) and (3, 1) format 4, (0, 10) and (3, 10) format 12; its Mac format 6 is not read.
TEST(characterMapDejaVuSansEverySubtable) {
    checkEverySubtable(test::dejaVuSans, 4);
}

TEST(characterMapPreferredInTestFonts) {
    CHECK_EQUAL(preferredOf(test::readFontBytes(test::ahem)), "3/1 format 4");
    CHECK_EQUAL(preferredOf(test::readFontBytes(test::dejaVuSans)), "3/10 format 12");
}

// The spec: "If a font has both 16-bit and 32-bit Unicode subtables, the 32-bit encoding should be used"; Windows'
// Unicode BMP (3, 1) before the Unicode platform's (0, 3); the symbol encoding (3, 0) only when nothing else is.
TEST(characterMapPreference) {
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 3, .encodingID = 1, .subtable = letterA},
                                          {.platformID = 3, .encodingID = 10, .subtable = letterAWide}})),
                "3/10 format 12");
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 0, .encodingID = 4, .subtable = letterAWide},
                                          {.platformID = 3, .encodingID = 1, .subtable = letterA}})),
                "0/4 format 12");
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 0, .encodingID = 3, .subtable = letterA},
                                          {.platformID = 3, .encodingID = 1, .subtable = letterA}})),
                "3/1 format 4");
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 3, .encodingID = 0, .subtable = letterA},
                                          {.platformID = 0, .encodingID = 3, .subtable = letterA}})),
                "0/3 format 4");
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 3, .encodingID = 0, .subtable = letterA}})), "3/0 format 4");
}

// A record is taken by the format its subtable has, not the one its encoding usually has; a format we do not read is
// passed over, and with none left the font has no cmap we read.
TEST(characterMapFormatsRead) {
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 3, .encodingID = 10, .subtable = letterA}})), "3/10 format 4");
    const std::vector<std::uint8_t> format6 = test::ByteWriter{}.u16(6).u16(12).u16(0).u16(0x41).u16(1).u16(1).bytes;
    CHECK_EQUAL(preferredOf(fontWithCmap({{.platformID = 3, .encodingID = 10, .subtable = format6},
                                          {.platformID = 3, .encodingID = 1, .subtable = letterA}})),
                "3/1 format 4");
    CHECK_EQUAL(cmapResult({{.platformID = 3, .encodingID = 1, .subtable = format6}}), "NoUsableCmap");
    CHECK_EQUAL(cmapResult({{.platformID = 1, .encodingID = 0, .subtable = letterA}}), "NoUsableCmap");
}

TEST(characterMapMissing) {
    CHECK_EQUAL(cmapResult(test::fontFile(test::minimalFont())), "MissingTable");
}

// idDelta is added modulo 65536: U+0041 minus 0x40 is glyph 1, U+FFF0 plus 0x20 wraps to glyph 16.
TEST(characterMapFormat4Delta) {
    const MappedFont map = mapped({{.subtable = test::format4Subtable({
                                        {.startCode = 0x41, .endCode = 0x43, .idDelta = -0x40},
                                        {.startCode = 0xFFF0, .endCode = 0xFFFF, .idDelta = 0x20},
                                    })}});
    CHECK_EQUAL(map.glyphFor(0x41), 1);
    CHECK_EQUAL(map.glyphFor(0x43), 3);
    CHECK_EQUAL(map.glyphFor(0xFFF0), 16);
    CHECK_EQUAL(map.glyphFor(0xFFFF), 31);
}

// The symbol encoding's glyphs sit at U+F000 and above: U+0041 finds U+F041's, unless it has its own; nothing past
// U+00FF does, and a Unicode subtable never looks there.
// (idDelta wraps modulo 65536: U+F041 plus 0x0FC9 is glyph 10, U+F141 plus 0x0ED3 glyph 20.)
TEST(characterMapSymbolEncoding) {
    const std::vector<std::uint8_t> symbols = test::format4Subtable({
        {.startCode = 0x42, .endCode = 0x42, .idDelta = 50 - 0x42},
        {.startCode = 0xF041, .endCode = 0xF042, .idDelta = 0x0FC9},
        {.startCode = 0xF141, .endCode = 0xF141, .idDelta = 0x0ED3},
        {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
    });
    const MappedFont symbol = mapped({{.platformID = 3, .encodingID = 0, .subtable = symbols}});
    CHECK_EQUAL(symbol.glyphFor(0x41), 10);
    CHECK_EQUAL(symbol.glyphFor(0xF041), 10);
    CHECK_EQUAL(symbol.glyphFor(0x42), 50);
    CHECK_EQUAL(symbol.glyphFor(0x141), 0);
    CHECK_EQUAL(symbol.glyphFor(0x43), 0);
    const MappedFont unicode = mapped({{.platformID = 3, .encodingID = 1, .subtable = symbols}});
    CHECK_EQUAL(unicode.glyphFor(0x41), 0);
    CHECK_EQUAL(unicode.glyphFor(0xF041), 10);
}

// Between segments, before the first, past U+FFFF: no glyph.
TEST(characterMapFormat4Gaps) {
    const MappedFont map = mapped({{.subtable = test::format4Subtable({
                                        {.startCode = 0x41, .endCode = 0x43, .idDelta = -0x40},
                                        {.startCode = 0x61, .endCode = 0x63, .idDelta = -0x50},
                                        {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                    })}});
    CHECK_EQUAL(map.glyphFor(0x40), 0);
    CHECK_EQUAL(map.glyphFor(0x44), 0);
    CHECK_EQUAL(map.glyphFor(0x60), 0);
    CHECK_EQUAL(map.glyphFor(0x61), 17);
    CHECK_EQUAL(map.glyphFor(0x63), 19);
    CHECK_EQUAL(map.glyphFor(0x64), 0);
    CHECK_EQUAL(map.glyphFor(0x0), 0);
    CHECK_EQUAL(map.glyphFor(0x10041), 0);
    CHECK_EQUAL(map.glyphFor(0xFFFFFFFF), 0);
}

// The second form: glyphs read through idRangeOffset, then idDelta added, except to 0, which stays missing.
TEST(characterMapFormat4RangeOffset) {
    const MappedFont map = mapped({{.subtable = test::format4Subtable({
                                        {.startCode = 0x30, .endCode = 0x32, .idDelta = 0, .glyphs = {7, 0, 9}},
                                        {.startCode = 0x41, .endCode = 0x42, .idDelta = 5, .glyphs = {20, 0}},
                                        {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                    })}});
    CHECK_EQUAL(map.glyphFor(0x30), 7);
    CHECK_EQUAL(map.glyphFor(0x31), 0);
    CHECK_EQUAL(map.glyphFor(0x32), 9);
    CHECK_EQUAL(map.glyphFor(0x41), 25);
    CHECK_EQUAL(map.glyphFor(0x42), 0);
}

// A glyph past numGlyphs (100 here) is no glyph: later tables are read by glyph number.
TEST(characterMapGlyphPastNumGlyphs) {
    const MappedFont format4 = mapped({{.subtable = test::format4Subtable({
                                            {.startCode = 0x41, .endCode = 0x42, .idDelta = 98 - 0x41},
                                            {.startCode = 0x50, .endCode = 0x50, .glyphs = {100}},
                                            {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                        })}});
    CHECK_EQUAL(format4.glyphFor(0x41), 98);
    CHECK_EQUAL(format4.glyphFor(0x42), 99);
    CHECK_EQUAL(format4.glyphFor(0x50), 0);
    const MappedFont format12 =
        mapped({{.platformID = 3, .encodingID = 10, .subtable = test::format12Subtable({{0x41, 0x45, 98}})}});
    CHECK_EQUAL(format12.glyphFor(0x42), 99);
    CHECK_EQUAL(format12.glyphFor(0x43), 0);
}

// Groups map their range in order; between, before and after them, no glyph; a start glyph near 2^32 cannot wrap.
TEST(characterMapFormat12) {
    const MappedFont map = mapped({{.platformID = 3,
                                    .encodingID = 10,
                                    .subtable = test::format12Subtable({
                                        {0x41, 0x43, 1},
                                        {0x1F600, 0x1F602, 10},
                                        {0x10FFFD, 0x10FFFF, 0xFFFFFFFF},
                                    })}});
    CHECK_EQUAL(map.glyphFor(0x40), 0);
    CHECK_EQUAL(map.glyphFor(0x41), 1);
    CHECK_EQUAL(map.glyphFor(0x43), 3);
    CHECK_EQUAL(map.glyphFor(0x44), 0);
    CHECK_EQUAL(map.glyphFor(0x1F601), 11);
    CHECK_EQUAL(map.glyphFor(0x1F603), 0);
    // 0xFFFFFFFF + 1 and + 2: in 32 bits they would wrap to glyphs 0 and 1.
    CHECK_EQUAL(map.glyphFor(0x10FFFE), 0);
    CHECK_EQUAL(map.glyphFor(0x10FFFF), 0);
    CHECK_EQUAL(map.glyphFor(0x110000), 0);
}

// The cmap header and its records: cut short, or a subtable starting past the table's end.
TEST(characterMapBrokenHeader) {
    const auto withCmapBytes = [](std::vector<std::uint8_t> cmap) {
        auto tables = test::withTable(test::minimalFont(), test::FontTable{.tag = "cmap", .bytes = std::move(cmap)});
        return cmapResult(test::fontFile(tables));
    };
    CHECK_EQUAL(withCmapBytes({0, 0, 0}), "BadCmap");
    CHECK_EQUAL(withCmapBytes(test::ByteWriter{}.u16(0).u16(2).u16(3).u16(1).u32(12).bytes), "BadCmap");
    CHECK_EQUAL(withCmapBytes(test::ByteWriter{}.u16(0).u16(1).u16(3).u16(1).u32(400).bytes), "BadCmap");
    // Pointing at the table's last byte: not even a format number fits.
    CHECK_EQUAL(withCmapBytes(test::ByteWriter{}.u16(0).u16(1).u16(3).u16(1).u32(12).u8(0).bytes), "BadCmap");
}

// Each structural rule of format 4, refused when broken.
TEST(characterMapBrokenFormat4) {
    const test::Format4Segment last{.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1};
    const auto result = [](const std::vector<std::uint8_t>& subtable) { return cmapResult({{.subtable = subtable}}); };
    // The last segment must end at 0xFFFF.
    CHECK_EQUAL(result(test::format4Subtable({{.startCode = 0x41, .endCode = 0x41}})), "BadCmap");
    // A start past its end; segments out of order; two overlapping.
    CHECK_EQUAL(result(test::format4Subtable({{.startCode = 0x42, .endCode = 0x41}, last})), "BadCmap");
    CHECK_EQUAL(result(test::format4Subtable(
                    {{.startCode = 0x61, .endCode = 0x62}, {.startCode = 0x41, .endCode = 0x42}, last})),
                "BadCmap");
    CHECK_EQUAL(result(test::format4Subtable(
                    {{.startCode = 0x41, .endCode = 0x50}, {.startCode = 0x50, .endCode = 0x60}, last})),
                "BadCmap");
    // idRangeOffset reaching past the subtable: three characters, two glyphs.
    CHECK_EQUAL(result(test::format4Subtable({{.startCode = 0x41, .endCode = 0x43, .glyphs = {1, 2}}, last})),
                "BadCmap");
    // No segments; an odd segCountX2.
    CHECK_EQUAL(result(test::format4Subtable({})), "BadCmap");
    std::vector<std::uint8_t> odd = test::format4Subtable({last});
    odd[7] = 3;
    CHECK_EQUAL(result(odd), "BadCmap");
    // The length past the table's end; the arrays past the length.
    std::vector<std::uint8_t> longer = test::format4Subtable({last});
    longer[2] = 0x10;
    CHECK_EQUAL(result(longer), "BadCmap");
    std::vector<std::uint8_t> shorter = test::format4Subtable({last});
    shorter[3] = 20;
    CHECK_EQUAL(result(shorter), "BadCmap");
    // The header alone cut short.
    CHECK_EQUAL(result({0, 4, 0, 10, 0, 0, 0, 2}), "BadCmap");
    CHECK_EQUAL(result(test::format4Subtable({{.startCode = 0x41, .endCode = 0x41, .idDelta = -0x40}, last})), "read");
}

// Each structural rule of format 12, refused when broken.
TEST(characterMapBrokenFormat12) {
    const auto result = [](const std::vector<std::uint8_t>& subtable) {
        return cmapResult({{.platformID = 3, .encodingID = 10, .subtable = subtable}});
    };
    CHECK_EQUAL(result(test::format12Subtable({{0x41, 0x40, 1}})), "BadCmap");
    CHECK_EQUAL(result(test::format12Subtable({{0x41, 0x110000, 1}})), "BadCmap");
    CHECK_EQUAL(result(test::format12Subtable({{0x61, 0x62, 1}, {0x41, 0x42, 1}})), "BadCmap");
    CHECK_EQUAL(result(test::format12Subtable({{0x41, 0x50, 1}, {0x50, 0x60, 1}})), "BadCmap");
    // numGroups past the length; the length past the table.
    std::vector<std::uint8_t> moreGroups = test::format12Subtable({{0x41, 0x42, 1}});
    moreGroups[15] = 2;
    CHECK_EQUAL(result(moreGroups), "BadCmap");
    std::vector<std::uint8_t> longer = test::format12Subtable({{0x41, 0x42, 1}});
    longer[6] = 1;
    CHECK_EQUAL(result(longer), "BadCmap");
    CHECK_EQUAL(result({0, 12, 0, 0, 0, 0}), "BadCmap");
    CHECK_EQUAL(result(test::format12Subtable({})), "read");
    CHECK_EQUAL(result(test::format12Subtable({{0x41, 0x42, 1}, {0x43, 0x43, 1}})), "read");
}

// readCmapSubtable: the encoding asked for, or NoUsableCmap when the font has none of a format we read.
TEST(characterMapSubtableByEncoding) {
    const auto bytes = fontWithCmap({{.platformID = 0, .encodingID = 3, .subtable = letterA},
                                     {.platformID = 3, .encodingID = 10, .subtable = letterAWide}});
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto narrow = text::readCmapSubtable(*font, 0, 3);
    REQUIRE(narrow.has_value());
    CHECK_EQUAL(narrow->glyphFor(0x41), 1);
    const auto wide = text::readCmapSubtable(*font, 3, 10);
    REQUIRE(wide.has_value());
    CHECK_EQUAL(wide->glyphFor(0x41), 2);
    CHECK_EQUAL(text::nameOf(text::readCmapSubtable(*font, 3, 1).error()), "NoUsableCmap");
}

// Whatever the bytes, reading the cmap and mapping answers and never throws (rule 9): Ahem with each of 4000 bytes of
// its cmap changed, by a fixed sequence.
TEST(characterMapNeverThrows) {
    const std::vector<std::uint8_t> ahem = test::readFontBytes(test::ahem);
    const test::FontDump dump = test::readFontDump(test::ahem);
    std::size_t start = 0;
    std::size_t length = 0;
    for (const test::DumpedTable& table : dump.tables()) {
        if (table.tag == "cmap") {
            start = table.offset;
            length = table.length;
        }
    }
    REQUIRE(length > 0);
    std::uint32_t state = 54321;
    auto next = [&] {
        state = state * 1103515245u + 12345u;
        return state >> 8;
    };
    int read = 0;
    for (int trial = 0; trial < 4000; ++trial) {
        std::vector<std::uint8_t> changed = ahem;
        changed[start + next() % length] = static_cast<std::uint8_t>(next());
        const auto font = text::openFont(base::ByteView(changed));
        REQUIRE(font.has_value());
        const auto map = text::readCharacterMap(*font);
        if (map) {
            ++read;
            for (char32_t codePoint : {0x0, 0x41, 0xE9, 0xFFFF, 0x1F643}) {
                CHECK(map->glyphFor(codePoint) < font->maxp.numGlyphs);
            }
        }
    }
    // Enough changed tables still read for glyphFor to run on them: 1396 of the 4000 do; the rest break a rule and are
    // refused.
    CHECK(read > 1000);
}

namespace {

// The code points each system face is asked for: every one to U+2FFF (the alphabets, punctuation and symbols text
// uses most), then every 251st to U+10FFFF, so each of the cache's slots sees keys of many high bits.
std::vector<char32_t> sampledCodePoints() {
    std::vector<char32_t> codePoints;
    for (char32_t codePoint = 0; codePoint < 0x3000; ++codePoint) {
        codePoints.push_back(codePoint);
    }
    for (char32_t codePoint = 0x3000; codePoint <= lastCodePoint; codePoint += 251) {
        codePoints.push_back(codePoint);
    }
    return codePoints;
}

// The first code point the cache answers differently from the map, or "": each asked twice in a row (the second
// from the cache), then all again, when each slot holds a later key.
std::string firstCacheDifference(const text::CharacterMap& map, const std::vector<char32_t>& codePoints) {
    text::CharacterMapCache cache;
    for (int pass = 0; pass < 2; ++pass) {
        for (const char32_t codePoint : codePoints) {
            const std::uint16_t want = map.glyphFor(codePoint);
            const int asks = pass == 0 ? 2 : 1;
            for (int ask = 0; ask < asks; ++ask) {
                if (const std::uint16_t got = cache.glyphFor(map, codePoint); got != want) {
                    return std::format("U+{:04X} gave {}, not {}", static_cast<std::uint32_t>(codePoint), got, want);
                }
            }
        }
    }
    return "";
}

} // namespace

// U+0041 and U+0141 share a slot (their low 8 bits): each finds its own glyph, asked in turn and again; U+0241, which
// the font lacks, finds none after either.
TEST(characterMapCacheSharedSlot) {
    const MappedFont font = mapped({{.subtable = test::format4Subtable({
                                         {.startCode = 0x41, .endCode = 0x41, .idDelta = 5 - 0x41},
                                         {.startCode = 0x141, .endCode = 0x141, .idDelta = 7 - 0x141},
                                         {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                     })}});
    text::CharacterMapCache cache;
    for (int round = 0; round < 2; ++round) {
        CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x41), 5);
        CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x41), 5);
        CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x141), 7);
        CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x141), 7);
        CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x241), 0);
    }
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x41), 5);
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x241), 0);
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x241), 0);
}

// The symbol encoding's U+0041 finds U+F041's glyph through the cache too, and U+F041 its own, sharing that slot.
TEST(characterMapCacheSymbolEncoding) {
    const MappedFont symbol = mapped({{.platformID = 3,
                                       .encodingID = 0,
                                       .subtable = test::format4Subtable({
                                           {.startCode = 0xF041, .endCode = 0xF041, .idDelta = 0x0FC9},
                                           {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                       })}});
    text::CharacterMapCache cache;
    for (int round = 0; round < 2; ++round) {
        CHECK_EQUAL(cache.glyphFor(symbol.characterMap(), 0x41), 10);
        CHECK_EQUAL(cache.glyphFor(symbol.characterMap(), 0xF041), 10);
        CHECK_EQUAL(cache.glyphFor(symbol.characterMap(), 0x42), 0);
    }
}

// A code point past 21 bits is never kept, and finds what the map finds: none.
TEST(characterMapCacheWideCodePoint) {
    const MappedFont font = mapped({{.subtable = letterA}});
    text::CharacterMapCache cache;
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x41), 1);
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x200041), 0);
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0xFFFFFFFF), 0);
    CHECK_EQUAL(cache.glyphFor(font.characterMap(), 0x41), 1);
}

// Every system face's preferred cmap, through the cache, gives what the map gives at every sampled code point.
TEST(characterMapCacheAsMapInSystemFaces) {
    const std::vector<char32_t> codePoints = sampledCodePoints();
    int checked = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        const auto map = text::readCharacterMap(*font);
        if (!map) {
            continue;
        }
        ++checked;
        if (const std::string difference = firstCacheDifference(*map, codePoints); !difference.empty()) {
            wrong.push_back(
                std::format("{} face {}: {}", test::lowercaseFileName(face.path), face.faceIndex, difference));
        }
    }
    CHECK(checked > 100);
    CHECK_EQUAL(wrong.size(), 0u);
    for (std::size_t index = 0; index < wrong.size() && index < 10; ++index) {
        CHECK_EQUAL(wrong[index], "");
    }
}
