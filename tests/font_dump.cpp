#include "font_dump.h"
#include "test.h"

#include <algorithm>
#include <charconv>
#include <ranges>
#include <stdexcept>

namespace test {

const TestFont ahem{
    .name = "Ahem",
    .fontPath = "build/third_party/fonts/Ahem/Ahem.ttf",
    .dumpPath = "build/third_party/font_dumps/ahem.txt",
};

const TestFont dejaVuSans{
    .name = "DejaVu Sans",
    .fontPath = "build/third_party/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf",
    .dumpPath = "build/third_party/font_dumps/dejavu_sans.txt",
};

namespace {

std::int64_t parseNumber(std::string_view text) {
    const bool hex = text.starts_with("0x");
    const std::string_view digits = hex ? text.substr(2) : text;
    std::int64_t value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value, hex ? 16 : 10);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
        throw std::runtime_error("font dump: \"" + std::string(text) + "\" is no number");
    }
    return value;
}

std::vector<std::string_view> wordsOf(std::string_view line) {
    std::vector<std::string_view> words;
    for (auto word : std::views::split(line, ' ')) {
        words.emplace_back(word.begin(), word.end());
    }
    return words;
}

std::string keyOf(std::string_view table, std::string_view field) {
    return std::string(table) + " " + std::string(field);
}

// 'table "<tag>" checksum 0x... offset ... length ...': the tag is quoted, as it may end in a space.
DumpedTable parseTableLine(std::string_view line) {
    const std::size_t open = line.find('"');
    const std::size_t close = open == std::string_view::npos ? open : line.find('"', open + 1);
    const std::vector<std::string_view> words =
        close == std::string_view::npos ? std::vector<std::string_view>{} : wordsOf(line.substr(close + 2));
    if (close != open + 5 || words.size() != 6 || words[0] != "checksum" || words[2] != "offset" ||
        words[4] != "length") {
        throw std::runtime_error("font dump: cannot read \"" + std::string(line) + "\"");
    }
    return {
        .tag = std::string(line.substr(open + 1, 4)),
        .checksum = static_cast<std::uint32_t>(parseNumber(words[1])),
        .offset = static_cast<std::uint32_t>(parseNumber(words[3])),
        .length = static_cast<std::uint32_t>(parseNumber(words[5])),
    };
}

} // namespace

FontDump::FontDump(std::string_view text) {
    for (auto range : std::views::split(text, '\n')) {
        const std::string_view line(range.begin(), range.end());
        if (line.empty() || line.starts_with('#')) {
            continue;
        }
        if (line.starts_with("table ")) {
            tableRecords.push_back(parseTableLine(line));
            continue;
        }
        const std::vector<std::string_view> words = wordsOf(line);
        if (line.starts_with("cmap-")) {
            parseCmapLine(words);
            continue;
        }
        if (line.starts_with("glyph-")) {
            parseGlyphLine(line, words);
            continue;
        }
        if (words.size() < 3 || words.size() % 2 == 0) {
            throw std::runtime_error("font dump: cannot read \"" + std::string(line) + "\"");
        }
        for (std::size_t index = 1; index < words.size(); index += 2) {
            values[keyOf(words[0], words[index])] = parseNumber(words[index + 1]);
        }
    }
}

std::int64_t FontDump::number(std::string_view table, std::string_view field) const {
    const auto found = values.find(keyOf(table, field));
    if (found == values.end()) {
        throw std::runtime_error("font dump: no \"" + keyOf(table, field) + "\"");
    }
    return found->second;
}

bool FontDump::has(std::string_view table, std::string_view field) const {
    return values.contains(keyOf(table, field));
}

const std::vector<DumpedTable>& FontDump::tables() const {
    return tableRecords;
}

// "cmap-subtable platform 3 encoding 1 format 4", then "cmap-map 3 1 0041 36" a character, the code in hex.
void FontDump::parseCmapLine(const std::vector<std::string_view>& words) {
    if (words.size() == 7 && words[0] == "cmap-subtable" && words[1] == "platform" && words[3] == "encoding" &&
        words[5] == "format") {
        const DumpedSubtable subtable{
            .platformID = static_cast<std::uint16_t>(parseNumber(words[2])),
            .encodingID = static_cast<std::uint16_t>(parseNumber(words[4])),
            .format = static_cast<std::uint16_t>(parseNumber(words[6])),
        };
        subtables.push_back(subtable);
        mappings[{subtable.platformID, subtable.encodingID}];
        return;
    }
    if (words.size() == 5 && words[0] == "cmap-map") {
        const auto platformID = static_cast<std::uint16_t>(parseNumber(words[1]));
        const auto encodingID = static_cast<std::uint16_t>(parseNumber(words[2]));
        mappings[{platformID, encodingID}].push_back({
            .codePoint = static_cast<char32_t>(parseNumber("0x" + std::string(words[3]))),
            .glyph = static_cast<std::uint16_t>(parseNumber(words[4])),
        });
        return;
    }
    throw std::runtime_error("font dump: cannot read a cmap line starting \"" + std::string(words.at(0)) + "\"");
}

DumpedGlyph& FontDump::glyphAt(std::string_view number) {
    const auto glyph = static_cast<std::size_t>(parseNumber(number));
    if (glyph > 0xFFFF) {
        throw std::runtime_error("font dump: glyph " + std::string(number) + " past 65535");
    }
    if (glyph >= glyphRecords.size()) {
        glyphRecords.resize(glyph + 1);
    }
    return glyphRecords[glyph];
}

// "glyph-metrics 36 advance 1401 lsb 16 contours 2 points 34", "glyph-path 36 M 0 0 ... Z" (no segments: no words).
void FontDump::parseGlyphLine(std::string_view line, const std::vector<std::string_view>& words) {
    if (words.size() == 10 && words[0] == "glyph-metrics" && words[2] == "advance" && words[4] == "lsb" &&
        words[6] == "contours" && words[8] == "points") {
        DumpedGlyph& glyph = glyphAt(words[1]);
        glyph.advance = parseNumber(words[3]);
        glyph.leftSideBearing = parseNumber(words[5]);
        glyph.contours = parseNumber(words[7]);
        glyph.points = parseNumber(words[9]);
        return;
    }
    if (words.size() >= 2 && words[0] == "glyph-path") {
        const std::size_t prefix = words[0].size() + 1 + words[1].size();
        glyphAt(words[1]).path = std::string(line.substr(std::min(prefix + 1, line.size())));
        return;
    }
    throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
}

const std::vector<DumpedGlyph>& FontDump::glyphs() const {
    return glyphRecords;
}

const std::vector<DumpedSubtable>& FontDump::cmapSubtables() const {
    return subtables;
}

const std::vector<DumpedMapping>& FontDump::cmapMappings(std::uint16_t platformID, std::uint16_t encodingID) const {
    const auto found = mappings.find({platformID, encodingID});
    if (found == mappings.end()) {
        throw std::runtime_error(std::format("font dump: no cmap subtable {} {}", platformID, encodingID));
    }
    return found->second;
}

std::vector<std::uint8_t> readFontBytes(const TestFont& font) {
    const std::string bytes = readSourceFile(font.fontPath);
    return {bytes.begin(), bytes.end()};
}

FontDump readFontDump(const TestFont& font) {
    return FontDump(readSourceFile(font.dumpPath));
}

} // namespace test
