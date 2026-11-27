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

// A glyph, lookup or class number, which fonts store in 16 bits.
std::uint16_t parseU16(std::string_view text) {
    const std::int64_t value = parseNumber(text);
    if (value < 0 || value > 0xFFFF) {
        throw std::runtime_error("font dump: \"" + std::string(text) + "\" is not a 16-bit number");
    }
    return static_cast<std::uint16_t>(value);
}

// Four numbers from words[at]: x and y placement, x and y advance.
DumpedValue parseValue(const std::vector<std::string_view>& words, std::size_t at) {
    return {
        .xPlacement = parseNumber(words[at]),
        .yPlacement = parseNumber(words[at + 1]),
        .xAdvance = parseNumber(words[at + 2]),
        .yAdvance = parseNumber(words[at + 3]),
    };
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
        if (line.starts_with("gpos-") || line.starts_with("gdef-") || line.starts_with("kern-")) {
            parseKerningLine(line, words);
            continue;
        }
        if (line.starts_with("gsub-context")) {
            parseContextLine(line, words);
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

// 'gpos-kern-script "latn" lookups 14 15' (the tag quoted, as it may end in a space), "gpos-lookup 14 type 2 flag 0
// subtables 1", "gpos-pair 14 36 57 first 0 0 -76 0 second 0 0 0 0" (after its lookup's line), "gdef-class 120 3",
// "kern-table version 0", "kern-subtable 0 coverage 1 format 0" and "kern-pair 0 36 57 -76" (after its subtable's
// line).
void FontDump::parseKerningLine(std::string_view line, const std::vector<std::string_view>& words) {
    const std::string_view kind = words[0];
    constexpr std::string_view scriptStart = "gpos-kern-script \"";
    constexpr std::size_t tagAt = scriptStart.size();
    if (line.starts_with(scriptStart) && line.size() >= tagAt + 6 && line[tagAt + 4] == '"' && line[tagAt + 5] == ' ') {
        const std::vector<std::string_view> rest = wordsOf(line.substr(tagAt + 6));
        if (!rest.empty() && rest[0] == "lookups") {
            std::vector<std::uint16_t>& scriptLookups = scripts[std::string(line.substr(tagAt, 4))];
            for (std::size_t index = 1; index < rest.size(); ++index) {
                scriptLookups.push_back(parseU16(rest[index]));
            }
            return;
        }
    }
    if (kind == "gpos-lookup" && words.size() == 8 && words[2] == "type" && words[4] == "flag" &&
        words[6] == "subtables") {
        lookups[parseU16(words[1])] = {
            .type = parseU16(words[3]),
            .flag = parseU16(words[5]),
            .subtables = parseU16(words[7]),
            .pairs = {},
        };
        return;
    }
    if (kind == "gpos-pair" && words.size() == 14 && words[4] == "first" && words[9] == "second" &&
        lookups.contains(parseU16(words[1]))) {
        lookups[parseU16(words[1])].pairs.push_back({
            .left = parseU16(words[2]),
            .right = parseU16(words[3]),
            .first = parseValue(words, 5),
            .second = parseValue(words, 10),
        });
        return;
    }
    if (kind == "gdef-class" && words.size() == 3) {
        classes[parseU16(words[1])] = parseU16(words[2]);
        return;
    }
    if (kind == "kern-table" && words.size() == 3 && words[1] == "version") {
        values[keyOf(kind, words[1])] = parseNumber(words[2]);
        return;
    }
    if (kind == "kern-subtable" && words.size() == 6 && parseNumber(words[1]) == std::ssize(kernTableSubtables) &&
        words[2] == "coverage" && words[4] == "format") {
        kernTableSubtables.push_back({.coverage = parseU16(words[3]), .format = parseU16(words[5]), .pairs = {}});
        return;
    }
    if (kind == "kern-pair" && words.size() == 5 && parseNumber(words[1]) + 1 == std::ssize(kernTableSubtables)) {
        kernTableSubtables.back().pairs.push_back({
            .left = parseU16(words[2]),
            .right = parseU16(words[3]),
            .value = parseNumber(words[4]),
        });
        return;
    }
    throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
}

namespace {

// A rule line's words from "backtrack" on: the numbers after each of its four keywords, records as "sequence:lookup".
DumpedContextRule parseContextRule(std::string_view line, const std::vector<std::string_view>& words) {
    constexpr std::string_view keywords[] = {"backtrack", "input", "lookahead", "records"};
    DumpedContextRule rule;
    std::vector<std::uint16_t>* sequences[] = {&rule.backtrack, &rule.laterInput, &rule.lookahead};
    std::size_t section = 0;
    for (std::size_t index = 5; index < words.size(); ++index) {
        if (section + 1 < std::size(keywords) && words[index] == keywords[section + 1]) {
            ++section;
            continue;
        }
        if (section < 3) {
            sequences[section]->push_back(parseU16(words[index]));
            continue;
        }
        const std::size_t colon = words[index].find(':');
        if (colon == std::string_view::npos) {
            throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
        }
        rule.records.emplace_back(parseU16(words[index].substr(0, colon)), parseU16(words[index].substr(colon + 1)));
    }
    if (words.size() < 5 || words[4] != keywords[0] || section != 3) {
        throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
    }
    return rule;
}

} // namespace

// "gsub-context 3 0 type 6 format 2 sets 5" a subtable, then after it "gsub-context-covered 3 0 36 37",
// "gsub-context-class 3 0 input 36 1" and "gsub-context-rule 3 0 1 backtrack 2 input 1 lookahead records 0:12".
void FontDump::parseContextLine(std::string_view line, const std::vector<std::string_view>& words) {
    const std::string_view kind = words[0];
    const std::pair<std::uint16_t, std::uint16_t> key = words.size() >= 3
                                                            ? std::pair(parseU16(words[1]), parseU16(words[2]))
                                                            : std::pair<std::uint16_t, std::uint16_t>();
    if (kind == "gsub-context" && words.size() == 9 && words[3] == "type" && words[5] == "format" &&
        words[7] == "sets") {
        contexts[key] = {
            .type = parseU16(words[4]),
            .format = parseU16(words[6]),
            .covered = {},
            .backtrackClasses = {},
            .inputClasses = {},
            .lookaheadClasses = {},
            .sets = std::vector<std::vector<DumpedContextRule>>(parseU16(words[8])),
        };
        return;
    }
    const auto found = contexts.find(key);
    if (words.size() < 3 || found == contexts.end()) {
        throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
    }
    DumpedContextSubtable& subtable = found->second;
    if (kind == "gsub-context-covered") {
        for (std::size_t index = 3; index < words.size(); ++index) {
            subtable.covered.push_back(parseU16(words[index]));
        }
        return;
    }
    if (kind == "gsub-context-class" && words.size() == 6) {
        const std::map<std::string_view, std::map<std::uint16_t, std::uint16_t>*> classDefs = {
            {"backtrack", &subtable.backtrackClasses},
            {"input", &subtable.inputClasses},
            {"lookahead", &subtable.lookaheadClasses},
        };
        const auto classDef = classDefs.find(words[3]);
        if (classDef != classDefs.end()) {
            (*classDef->second)[parseU16(words[4])] = parseU16(words[5]);
            return;
        }
    }
    if (kind == "gsub-context-rule" && words.size() >= 4 && parseU16(words[3]) < subtable.sets.size()) {
        subtable.sets[parseU16(words[3])].push_back(parseContextRule(line, words));
        return;
    }
    throw std::runtime_error("font dump: cannot read \"" + std::string(line.substr(0, 60)) + "\"");
}

const std::map<std::pair<std::uint16_t, std::uint16_t>, DumpedContextSubtable>& FontDump::contextSubtables() const {
    return contexts;
}

const std::map<std::string, std::vector<std::uint16_t>, std::less<>>& FontDump::kernScripts() const {
    return scripts;
}

const std::map<std::uint16_t, DumpedLookup>& FontDump::kernLookups() const {
    return lookups;
}

const std::map<std::uint16_t, std::uint16_t>& FontDump::glyphClasses() const {
    return classes;
}

const std::vector<DumpedKernSubtable>& FontDump::kernSubtables() const {
    return kernTableSubtables;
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
