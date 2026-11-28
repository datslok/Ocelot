#include "font_builder.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/table_directory.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace test {

ByteWriter& ByteWriter::u8(std::uint8_t value) {
    bytes.push_back(value);
    return *this;
}

ByteWriter& ByteWriter::u16(std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value));
    return *this;
}

ByteWriter& ByteWriter::i16(std::int16_t value) {
    return u16(std::bit_cast<std::uint16_t>(value));
}

ByteWriter& ByteWriter::u32(std::uint32_t value) {
    u16(static_cast<std::uint16_t>(value >> 16));
    return u16(static_cast<std::uint16_t>(value));
}

ByteWriter& ByteWriter::tag(std::string_view name) {
    if (name.size() != 4) {
        throw std::invalid_argument("a tag is four characters, not \"" + std::string(name) + "\"");
    }
    for (char character : name) {
        bytes.push_back(static_cast<std::uint8_t>(character));
    }
    return *this;
}

ByteWriter& ByteWriter::zeros(std::size_t count) {
    bytes.insert(bytes.end(), count, 0);
    return *this;
}

namespace {

constexpr std::size_t directoryHeaderSize = 12;
constexpr std::size_t tableRecordSize = 16;

std::size_t paddedSize(std::size_t size) {
    return (size + 3) / 4 * 4;
}

// The sum of the table as big-endian 32-bit numbers, zero-padded to a multiple of 4 (OpenType, "Calculating
// checksums").
std::uint32_t checksumOf(const std::vector<std::uint8_t>& bytes) {
    std::uint32_t sum = 0;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        sum += static_cast<std::uint32_t>(bytes[index]) << (24 - 8 * (index % 4));
    }
    return sum;
}

// The search fields as the spec defines them: searchRange is 16 times the largest power of two at most numTables.
void writeDirectoryHeader(ByteWriter& writer, std::uint32_t sfntVersion, std::size_t numTables) {
    std::uint16_t entrySelector = 0;
    while ((std::size_t{2} << entrySelector) <= numTables) {
        ++entrySelector;
    }
    const auto searchRange = static_cast<std::uint16_t>(tableRecordSize << entrySelector);
    writer.u32(sfntVersion).u16(static_cast<std::uint16_t>(numTables)).u16(searchRange).u16(entrySelector);
    writer.u16(static_cast<std::uint16_t>(numTables * tableRecordSize - searchRange));
}

// The fonts' directories from start on, then all their tables, each font's offsets counted from the file's start.
std::vector<std::uint8_t> directoriesAndTables(const std::vector<std::vector<FontTable>>& fonts,
                                               std::uint32_t sfntVersion, ByteWriter writer) {
    std::size_t tableOffset = writer.bytes.size();
    for (const auto& tables : fonts) {
        tableOffset += directoryHeaderSize + tableRecordSize * tables.size();
    }
    for (const auto& tables : fonts) {
        writeDirectoryHeader(writer, sfntVersion, tables.size());
        for (const FontTable& table : tables) {
            writer.tag(table.tag).u32(checksumOf(table.bytes));
            writer.u32(static_cast<std::uint32_t>(tableOffset)).u32(static_cast<std::uint32_t>(table.bytes.size()));
            tableOffset += paddedSize(table.bytes.size());
        }
    }
    for (const auto& tables : fonts) {
        for (const FontTable& table : tables) {
            writer.bytes.insert(writer.bytes.end(), table.bytes.begin(), table.bytes.end());
            writer.zeros(paddedSize(table.bytes.size()) - table.bytes.size());
        }
    }
    return writer.bytes;
}

// The bytes cut or zero-padded to size, so a test can make a table short or long.
std::vector<std::uint8_t> sized(ByteWriter writer, std::size_t size) {
    writer.bytes.resize(size, 0);
    return writer.bytes;
}

} // namespace

std::vector<std::uint8_t> fontFile(const std::vector<FontTable>& tables, std::uint32_t sfntVersion) {
    return directoriesAndTables({tables}, sfntVersion, ByteWriter{});
}

std::vector<std::uint8_t> collectionFile(const std::vector<std::vector<FontTable>>& fonts) {
    ByteWriter header;
    header.tag("ttcf").u16(1).u16(0).u32(static_cast<std::uint32_t>(fonts.size()));
    std::size_t directoryOffset = 12 + 4 * fonts.size();
    for (const auto& tables : fonts) {
        header.u32(static_cast<std::uint32_t>(directoryOffset));
        directoryOffset += directoryHeaderSize + tableRecordSize * tables.size();
    }
    return directoriesAndTables(fonts, 0x00010000, header);
}

// Offsets as in the spec's table (https://learn.microsoft.com/en-us/typography/opentype/spec/head).
FontTable headTable(const HeadFields& fields) {
    ByteWriter writer;
    writer.u16(1).u16(0).u32(0x00010000).u32(0).u32(fields.magicNumber).u16(0).u16(fields.unitsPerEm);
    writer.zeros(16).i16(10).i16(-200).i16(510).i16(800).u16(0).u16(3).i16(2);
    writer.i16(fields.indexToLocFormat).i16(0);
    return {.tag = "head", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/hhea
FontTable hheaTable(const HheaFields& fields) {
    ByteWriter writer;
    writer.u16(1).u16(0).i16(fields.ascender).i16(fields.descender).i16(fields.lineGap).u16(600);
    writer.zeros(22).u16(fields.numberOfHMetrics);
    return {.tag = "hhea", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/maxp
FontTable maxpTable(const MaxpFields& fields) {
    ByteWriter writer;
    // maxPoints 3, maxContours 1, no composites; eight hinting maxima; maxComponentDepth 1.
    writer.u32(fields.version).u16(fields.numGlyphs).u16(3).u16(1).u16(0).u16(0).zeros(16).u16(1);
    return {.tag = "maxp", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/os2
FontTable os2Table(const Os2Fields& fields) {
    ByteWriter writer;
    writer.u16(fields.version).i16(550).u16(500).u16(5).u16(0).zeros(52).u16(fields.fsSelection).u16(0x20).u16(0x41);
    writer.i16(fields.sTypoAscender).i16(fields.sTypoDescender).i16(fields.sTypoLineGap);
    writer.u16(fields.usWinAscent).u16(fields.usWinDescent).u32(1).u32(0);
    writer.i16(fields.sxHeight).i16(fields.sCapHeight).u16(0).u16(0x20).u16(2).u16(0).u16(0);
    return {.tag = "OS/2", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#format-4-segment-mapping-to-delta-values
std::vector<std::uint8_t> format4Subtable(const std::vector<Format4Segment>& segments) {
    const auto segCount = static_cast<std::uint16_t>(segments.size());
    std::size_t glyphCount = 0;
    for (const Format4Segment& segment : segments) {
        glyphCount += segment.glyphs.size();
    }
    std::uint16_t entrySelector = 0;
    while ((2u << entrySelector) <= segCount) {
        ++entrySelector;
    }
    const auto searchRange = static_cast<std::uint16_t>(2u << entrySelector);
    ByteWriter writer;
    writer.u16(4).u16(static_cast<std::uint16_t>(16 + 8 * segCount + 2 * glyphCount)).u16(0);
    writer.u16(static_cast<std::uint16_t>(2 * segCount)).u16(searchRange).u16(entrySelector);
    writer.u16(static_cast<std::uint16_t>(2 * segCount - searchRange));
    for (const Format4Segment& segment : segments) {
        writer.u16(segment.endCode);
    }
    writer.u16(0);
    for (const Format4Segment& segment : segments) {
        writer.u16(segment.startCode);
    }
    for (const Format4Segment& segment : segments) {
        writer.i16(segment.idDelta);
    }
    // From each idRangeOffset entry to its segment's first glyph: past the rest of the entries, then past the glyphs
    // of the segments before.
    std::size_t glyphsBefore = 0;
    for (std::size_t index = 0; index < segments.size(); ++index) {
        const bool usesGlyphs = !segments[index].glyphs.empty();
        writer.u16(usesGlyphs ? static_cast<std::uint16_t>(2 * (segCount - index) + 2 * glyphsBefore) : 0);
        glyphsBefore += segments[index].glyphs.size();
    }
    for (const Format4Segment& segment : segments) {
        for (std::uint16_t glyph : segment.glyphs) {
            writer.u16(glyph);
        }
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#format-12-segmented-coverage
std::vector<std::uint8_t> format12Subtable(const std::vector<Format12Group>& groups) {
    ByteWriter writer;
    writer.u16(12).u16(0).u32(static_cast<std::uint32_t>(16 + 12 * groups.size())).u32(0);
    writer.u32(static_cast<std::uint32_t>(groups.size()));
    for (const Format12Group& group : groups) {
        writer.u32(group.startCharCode).u32(group.endCharCode).u32(group.startGlyphID);
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#cmap-header
FontTable cmapTable(const std::vector<CmapRecord>& records) {
    ByteWriter writer;
    writer.u16(0).u16(static_cast<std::uint16_t>(records.size()));
    std::size_t subtableOffset = 4 + 8 * records.size();
    for (const CmapRecord& record : records) {
        writer.u16(record.platformID).u16(record.encodingID).u32(static_cast<std::uint32_t>(subtableOffset));
        subtableOffset += record.subtable.size();
    }
    for (const CmapRecord& record : records) {
        writer.bytes.insert(writer.bytes.end(), record.subtable.begin(), record.subtable.end());
    }
    return {.tag = "cmap", .bytes = writer.bytes};
}

namespace {

// The flag bits of simple glyphs
// (https://learn.microsoft.com/en-us/typography/opentype/spec/glyf#simple-glyph-description).
constexpr std::uint8_t onCurvePoint = 0x01;
constexpr std::uint8_t repeatFlag = 0x08;

// One coordinate's delta: its flag bits (short, same-or-positive) and its bytes in the x or y array.
std::uint8_t writeDelta(std::int32_t delta, std::uint8_t shortBit, std::uint8_t sameOrPositiveBit, ByteWriter& bytes) {
    if (delta == 0) {
        return sameOrPositiveBit;
    }
    if (delta > -256 && delta < 256) {
        bytes.u8(static_cast<std::uint8_t>(delta < 0 ? -delta : delta));
        return static_cast<std::uint8_t>(shortBit | (delta > 0 ? sameOrPositiveBit : 0));
    }
    bytes.i16(static_cast<std::int16_t>(delta));
    return 0;
}

// Flags, a run of equal ones as the flag with the repeat bit and the count of repeats after the first.
void writeFlags(const std::vector<std::uint8_t>& flags, ByteWriter& writer) {
    for (std::size_t index = 0; index < flags.size();) {
        std::size_t run = 1;
        while (index + run < flags.size() && flags[index + run] == flags[index] && run < 256) {
            ++run;
        }
        if (run == 1) {
            writer.u8(flags[index]);
        } else {
            writer.u8(flags[index] | repeatFlag).u8(static_cast<std::uint8_t>(run - 1));
        }
        index += run;
    }
}

std::int16_t f2dot14(double value) {
    return static_cast<std::int16_t>(std::lround(value * 16384));
}

} // namespace

std::vector<std::uint8_t> simpleGlyph(const std::vector<std::vector<GlyphPoint>>& contours,
                                      std::uint16_t instructionLength) {
    ByteWriter writer;
    writer.i16(static_cast<std::int16_t>(contours.size())).zeros(8);
    std::size_t pointCount = 0;
    for (const auto& contour : contours) {
        pointCount += contour.size();
        writer.u16(static_cast<std::uint16_t>(pointCount - 1));
    }
    writer.u16(instructionLength).zeros(instructionLength);
    std::vector<std::uint8_t> flags;
    ByteWriter xBytes;
    ByteWriter yBytes;
    GlyphPoint previous;
    for (const auto& contour : contours) {
        for (const GlyphPoint& point : contour) {
            std::uint8_t flag = point.onCurve ? onCurvePoint : 0;
            flag |= writeDelta(point.x - previous.x, 0x02, 0x10, xBytes);
            flag |= writeDelta(point.y - previous.y, 0x04, 0x20, yBytes);
            flags.push_back(flag);
            previous = point;
        }
    }
    writeFlags(flags, writer);
    writer.bytes.insert(writer.bytes.end(), xBytes.bytes.begin(), xBytes.bytes.end());
    writer.bytes.insert(writer.bytes.end(), yBytes.bytes.begin(), yBytes.bytes.end());
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/glyf#composite-glyph-description
std::vector<std::uint8_t> compositeGlyph(const std::vector<Component>& components) {
    ByteWriter writer;
    writer.i16(-1).zeros(8);
    for (std::size_t index = 0; index < components.size(); ++index) {
        const Component& component = components[index];
        const auto fitsByte = [&](std::int32_t argument) {
            return component.matchPoints ? argument >= 0 && argument <= 255 : argument >= -128 && argument <= 127;
        };
        const bool words = component.forceWords || !fitsByte(component.argument1) || !fitsByte(component.argument2);
        std::uint16_t flags = 0;
        flags |= words ? 0x0001 : 0;
        flags |= component.matchPoints ? 0 : 0x0002;
        flags |= component.scale ? 0x0008 : 0;
        flags |= index + 1 < components.size() ? 0x0020 : 0;
        flags |= component.xyScale ? 0x0040 : 0;
        flags |= component.twoByTwo ? 0x0080 : 0;
        flags |= component.scaledComponentOffset ? 0x0800 : 0;
        writer.u16(flags).u16(component.glyph);
        for (std::int32_t argument : {component.argument1, component.argument2}) {
            if (words) {
                writer.u16(static_cast<std::uint16_t>(argument));
            } else {
                writer.u8(static_cast<std::uint8_t>(argument));
            }
        }
        if (component.scale) {
            writer.i16(f2dot14(*component.scale));
        }
        if (component.xyScale) {
            writer.i16(f2dot14((*component.xyScale)[0])).i16(f2dot14((*component.xyScale)[1]));
        }
        if (component.twoByTwo) {
            for (double value : *component.twoByTwo) {
                writer.i16(f2dot14(value));
            }
        }
    }
    return writer.bytes;
}

FontTable locaTable(const std::vector<std::uint32_t>& offsets, std::int16_t indexToLocFormat) {
    ByteWriter writer;
    for (std::uint32_t offset : offsets) {
        if (indexToLocFormat == 0) {
            writer.u16(static_cast<std::uint16_t>(offset / 2));
        } else {
            writer.u32(offset);
        }
    }
    return {.tag = "loca", .bytes = writer.bytes};
}

std::vector<FontTable> fontWithGlyphs(const std::vector<std::vector<std::uint8_t>>& glyphs,
                                      std::int16_t indexToLocFormat, std::uint16_t metricsCount) {
    const auto numGlyphs = static_cast<std::uint16_t>(glyphs.size());
    const std::uint16_t numberOfHMetrics = metricsCount == 0 ? numGlyphs : metricsCount;
    ByteWriter glyf;
    std::vector<std::uint32_t> offsets;
    for (const auto& glyph : glyphs) {
        offsets.push_back(static_cast<std::uint32_t>(glyf.bytes.size()));
        glyf.bytes.insert(glyf.bytes.end(), glyph.begin(), glyph.end());
        if (indexToLocFormat == 0) {
            glyf.zeros(glyph.size() % 2);
        }
    }
    offsets.push_back(static_cast<std::uint32_t>(glyf.bytes.size()));
    ByteWriter hmtx;
    for (std::uint16_t glyph = 0; glyph < numGlyphs; ++glyph) {
        if (glyph < numberOfHMetrics) {
            hmtx.u16(static_cast<std::uint16_t>(100 + glyph));
        }
        hmtx.i16(static_cast<std::int16_t>(glyph));
    }
    std::vector<FontTable> tables = minimalFont();
    tables = withTable(tables, headTable({.indexToLocFormat = indexToLocFormat}));
    tables = withTable(tables, maxpTable({.numGlyphs = numGlyphs}));
    tables = withTable(tables, hheaTable({.numberOfHMetrics = numberOfHMetrics}));
    tables = withTable(tables, {.tag = "glyf", .bytes = glyf.bytes});
    tables = withTable(tables, locaTable(offsets, indexToLocFormat));
    return withTable(tables, {.tag = "hmtx", .bytes = hmtx.bytes});
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#coverage-table
std::vector<std::uint8_t> coverageFormat1(const std::vector<std::uint16_t>& glyphs) {
    ByteWriter writer;
    writer.u16(1).u16(static_cast<std::uint16_t>(glyphs.size()));
    for (std::uint16_t glyph : glyphs) {
        writer.u16(glyph);
    }
    return writer.bytes;
}

namespace {

std::vector<std::uint8_t> rangeTable(std::uint16_t format, const std::vector<GlyphRange>& ranges) {
    ByteWriter writer;
    writer.u16(format).u16(static_cast<std::uint16_t>(ranges.size()));
    for (const GlyphRange& range : ranges) {
        writer.u16(range.startGlyph).u16(range.endGlyph).u16(range.value);
    }
    return writer.bytes;
}

} // namespace

std::vector<std::uint8_t> coverageFormat2(const std::vector<GlyphRange>& ranges) {
    return rangeTable(2, ranges);
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#class-definition-table
std::vector<std::uint8_t> classDefFormat1(std::uint16_t startGlyph, const std::vector<std::uint16_t>& classes) {
    ByteWriter writer;
    writer.u16(1).u16(startGlyph).u16(static_cast<std::uint16_t>(classes.size()));
    for (std::uint16_t value : classes) {
        writer.u16(value);
    }
    return writer.bytes;
}

std::vector<std::uint8_t> classDefFormat2(const std::vector<GlyphRange>& ranges) {
    return rangeTable(2, ranges);
}

namespace {

// The MarkGlyphSets table (https://learn.microsoft.com/en-us/typography/opentype/spec/gdef#mark-glyph-sets-table):
// format 1, the count, an Offset32 a set from the table's start, then each set's Coverage.
std::vector<std::uint8_t> markGlyphSetsTable(const std::vector<std::vector<std::uint8_t>>& sets) {
    ByteWriter writer;
    writer.u16(1).u16(static_cast<std::uint16_t>(sets.size()));
    std::size_t offset = 4 + 4 * sets.size();
    for (const auto& set : sets) {
        writer.u32(static_cast<std::uint32_t>(offset));
        offset += set.size();
    }
    for (const auto& set : sets) {
        writer.bytes.insert(writer.bytes.end(), set.begin(), set.end());
    }
    return writer.bytes;
}

} // namespace

// https://learn.microsoft.com/en-us/typography/opentype/spec/gdef#gdef-header
FontTable gdefTable(const GdefFields& fields) {
    const std::size_t headerSize = fields.minorVersion >= 3 ? 18 : fields.minorVersion == 2 ? 14 : 12;
    const auto sets = fields.markGlyphSets ? markGlyphSetsTable(*fields.markGlyphSets) : std::vector<std::uint8_t>{};
    const auto offsetOf = [](std::size_t at, bool present) { return static_cast<std::uint16_t>(present ? at : 0); };
    const std::size_t attachAt = headerSize + fields.glyphClassDef.size();
    const std::size_t setsAt = attachAt + fields.markAttachClassDef.size();
    ByteWriter writer;
    writer.u16(fields.majorVersion).u16(fields.minorVersion);
    writer.u16(offsetOf(headerSize, !fields.glyphClassDef.empty())).zeros(4);
    writer.u16(offsetOf(attachAt, !fields.markAttachClassDef.empty()));
    if (headerSize >= 14) {
        writer.u16(offsetOf(setsAt, fields.markGlyphSets.has_value()));
    }
    if (headerSize >= 18) {
        writer.u32(0);
    }
    for (const auto* table : {&fields.glyphClassDef, &fields.markAttachClassDef, &sets}) {
        writer.bytes.insert(writer.bytes.end(), table->begin(), table->end());
    }
    return {.tag = "GDEF", .bytes = writer.bytes};
}

namespace {

void append(std::vector<std::uint8_t>& bytes, const std::vector<std::uint8_t>& more) {
    bytes.insert(bytes.end(), more.begin(), more.end());
}

// A list of records {tag, Offset16} (tag empty for a LookupList's bare offsets), each table after the records.
std::vector<std::uint8_t> listOf(const std::vector<std::string>& tags,
                                 const std::vector<std::vector<std::uint8_t>>& tables) {
    const bool tagged = !tags.empty();
    ByteWriter writer;
    writer.u16(static_cast<std::uint16_t>(tables.size()));
    std::size_t offset = 2 + (tagged ? 6 : 2) * tables.size();
    for (std::size_t index = 0; index < tables.size(); ++index) {
        if (tagged) {
            writer.tag(tags[index]);
        }
        writer.u16(static_cast<std::uint16_t>(offset));
        offset += tables[index].size();
    }
    for (const auto& table : tables) {
        append(writer.bytes, table);
    }
    return writer.bytes;
}

// A LangSys: lookupOrderOffset (null), requiredFeatureIndex, the feature indices.
void writeLangSys(ByteWriter& writer, std::uint16_t requiredFeature, const std::vector<std::uint16_t>& features) {
    writer.u16(0).u16(requiredFeature).u16(static_cast<std::uint16_t>(features.size()));
    for (std::uint16_t feature : features) {
        writer.u16(feature);
    }
}

// defaultLangSysOffset, langSysCount, the LangSysRecords; then the default LangSys, then each record's.
std::vector<std::uint8_t> scriptTable(const LayoutScript& script) {
    const std::size_t headerSize = 4 + 6 * script.languages.size();
    const auto langSysSize = [](const std::vector<std::uint16_t>& features) { return 6 + 2 * features.size(); };
    std::size_t offset = headerSize + (script.defaultFeatures ? langSysSize(*script.defaultFeatures) : 0);
    ByteWriter writer;
    writer.u16(static_cast<std::uint16_t>(script.defaultFeatures ? headerSize : 0));
    writer.u16(static_cast<std::uint16_t>(script.languages.size()));
    for (const LayoutLanguage& language : script.languages) {
        writer.tag(language.tag).u16(static_cast<std::uint16_t>(offset));
        offset += langSysSize(language.features);
    }
    if (script.defaultFeatures) {
        writeLangSys(writer, script.defaultRequiredFeature, *script.defaultFeatures);
    }
    for (const LayoutLanguage& language : script.languages) {
        writeLangSys(writer, language.requiredFeature, language.features);
    }
    return writer.bytes;
}

std::vector<std::uint8_t> featureTable(const LayoutFeature& feature) {
    ByteWriter writer;
    writer.u16(0).u16(static_cast<std::uint16_t>(feature.lookups.size()));
    for (std::uint16_t lookup : feature.lookups) {
        writer.u16(lookup);
    }
    return writer.bytes;
}

std::vector<std::uint8_t> lookupTable(const LayoutLookup& lookup) {
    ByteWriter writer;
    writer.u16(lookup.type).u16(lookup.flag).u16(static_cast<std::uint16_t>(lookup.subtables.size()));
    std::size_t offset = 6 + 2 * lookup.subtables.size() + (lookup.markFilteringSet ? 2 : 0);
    for (const auto& subtable : lookup.subtables) {
        writer.u16(static_cast<std::uint16_t>(offset));
        offset += subtable.size();
    }
    if (lookup.markFilteringSet) {
        writer.u16(*lookup.markFilteringSet);
    }
    for (const auto& subtable : lookup.subtables) {
        append(writer.bytes, subtable);
    }
    return writer.bytes;
}

} // namespace

// https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2
namespace {

// FeatureVariations version 1.0 (chapter2 #featurevariations-table): the header and records, then each record's
// ConditionSet (its Offset32s, then the conditions) and FeatureTableSubstitution (its records, then the alternate
// Feature tables), all offsets from the table each belongs to.
std::vector<std::uint8_t> featureVariationsTable(const std::vector<LayoutVariation>& variations) {
    std::vector<std::uint8_t> bodies;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> offsets;
    const std::size_t headerSize = 8 + 8 * variations.size();
    for (const LayoutVariation& variation : variations) {
        ByteWriter conditionSet;
        conditionSet.u16(static_cast<std::uint16_t>(variation.conditions.size()));
        std::size_t conditionAt = 2 + 4 * variation.conditions.size();
        for (const LayoutCondition& condition : variation.conditions) {
            conditionSet.u32(static_cast<std::uint32_t>(conditionAt));
            conditionAt += condition.format == 1 ? 8 : 2;
        }
        for (const LayoutCondition& condition : variation.conditions) {
            conditionSet.u16(condition.format);
            if (condition.format == 1) {
                conditionSet.u16(condition.axis).i16(condition.minimum).i16(condition.maximum);
            }
        }
        ByteWriter substitution;
        substitution.u16(1).u16(0).u16(static_cast<std::uint16_t>(variation.substitutions.size()));
        std::size_t featureAt = 6 + 6 * variation.substitutions.size();
        for (const LayoutSubstitution& record : variation.substitutions) {
            substitution.u16(record.feature).u32(static_cast<std::uint32_t>(featureAt));
            featureAt += 4 + 2 * record.lookups.size();
        }
        for (const LayoutSubstitution& record : variation.substitutions) {
            append(substitution.bytes, featureTable({.tag = "", .lookups = record.lookups}));
        }
        const auto conditionsAt = static_cast<std::uint32_t>(headerSize + bodies.size());
        append(bodies, conditionSet.bytes);
        const auto substitutionAt = static_cast<std::uint32_t>(headerSize + bodies.size());
        append(bodies, substitution.bytes);
        offsets.emplace_back(conditionsAt, substitutionAt);
    }
    ByteWriter writer;
    writer.u16(1).u16(0).u32(static_cast<std::uint32_t>(variations.size()));
    for (const auto& [conditions, substitution] : offsets) {
        writer.u32(conditions).u32(substitution);
    }
    append(writer.bytes, bodies);
    return writer.bytes;
}

} // namespace

FontTable layoutTable(const std::vector<LayoutScript>& scripts, const std::vector<LayoutFeature>& features,
                      const std::vector<LayoutLookup>& lookups, std::string tag,
                      const std::vector<LayoutVariation>& variations) {
    std::vector<std::string> scriptTags;
    std::vector<std::vector<std::uint8_t>> scriptTables;
    for (const LayoutScript& script : scripts) {
        scriptTags.push_back(script.tag);
        scriptTables.push_back(scriptTable(script));
    }
    std::vector<std::string> featureTags;
    std::vector<std::vector<std::uint8_t>> featureTables;
    for (const LayoutFeature& feature : features) {
        featureTags.push_back(feature.tag);
        featureTables.push_back(featureTable(feature));
    }
    std::vector<std::vector<std::uint8_t>> lookupTables;
    for (const LayoutLookup& lookup : lookups) {
        lookupTables.push_back(lookupTable(lookup));
    }
    // An empty tag list makes the bare offsets of a LookupList; a ScriptList or FeatureList with no records is
    // the same two bytes either way.
    const auto scriptList = listOf(scriptTags, scriptTables);
    const auto featureList = listOf(featureTags, featureTables);
    const auto lookupList = listOf({}, lookupTables);
    const bool varied = !variations.empty();
    const std::size_t headerSize = varied ? 14 : 10;
    ByteWriter writer;
    writer.u16(1).u16(varied ? 1 : 0).u16(static_cast<std::uint16_t>(headerSize));
    writer.u16(static_cast<std::uint16_t>(headerSize + scriptList.size()));
    writer.u16(static_cast<std::uint16_t>(headerSize + scriptList.size() + featureList.size()));
    if (varied) {
        writer.u32(static_cast<std::uint32_t>(headerSize + scriptList.size() + featureList.size() + lookupList.size()));
    }
    append(writer.bytes, scriptList);
    append(writer.bytes, featureList);
    append(writer.bytes, lookupList);
    if (varied) {
        append(writer.bytes, featureVariationsTable(variations));
    }
    return {.tag = std::move(tag), .bytes = writer.bytes};
}

std::vector<std::uint8_t> extensionSubtable(std::uint16_t extensionLookupType,
                                            const std::vector<std::uint8_t>& subtable) {
    ByteWriter writer;
    writer.u16(1).u16(extensionLookupType).u32(8);
    append(writer.bytes, subtable);
    return writer.bytes;
}

namespace {

// The value's fields its format names, in the spec's order: x and y placement, x and y advance, then the four device
// offsets, written null.
void writeValue(ByteWriter& writer, std::uint16_t valueFormat, const PairValue& value) {
    const std::int16_t fields[] = {value.xPlacement, value.yPlacement, value.xAdvance, value.yAdvance};
    for (std::size_t bit = 0; bit < 4; ++bit) {
        if ((valueFormat & (1u << bit)) != 0) {
            writer.i16(fields[bit]);
        }
    }
    for (std::size_t bit = 4; bit < 8; ++bit) {
        if ((valueFormat & (1u << bit)) != 0) {
            writer.u16(0);
        }
    }
}

} // namespace

// https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#pair-adjustment-positioning-format-1-adjustments-for-glyph-pairs
std::vector<std::uint8_t> pairPosFormat1(std::uint16_t valueFormat1, std::uint16_t valueFormat2,
                                         const std::vector<std::uint8_t>& coverage,
                                         const std::vector<std::vector<PairRecord>>& pairSets) {
    std::vector<std::uint8_t> pairSetBytes;
    std::vector<std::size_t> pairSetOffsets;
    const std::size_t headerSize = 10 + 2 * pairSets.size();
    for (const auto& pairSet : pairSets) {
        pairSetOffsets.push_back(headerSize + coverage.size() + pairSetBytes.size());
        ByteWriter writer;
        writer.u16(static_cast<std::uint16_t>(pairSet.size()));
        for (const PairRecord& record : pairSet) {
            writer.u16(record.secondGlyph);
            writeValue(writer, valueFormat1, record.first);
            writeValue(writer, valueFormat2, record.second);
        }
        append(pairSetBytes, writer.bytes);
    }
    ByteWriter writer;
    writer.u16(1).u16(static_cast<std::uint16_t>(headerSize)).u16(valueFormat1).u16(valueFormat2);
    writer.u16(static_cast<std::uint16_t>(pairSets.size()));
    for (std::size_t offset : pairSetOffsets) {
        writer.u16(static_cast<std::uint16_t>(offset));
    }
    append(writer.bytes, coverage);
    append(writer.bytes, pairSetBytes);
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#pair-adjustment-positioning-format-2-class-pair-adjustment
std::vector<std::uint8_t> pairPosFormat2(const PairPosFormat2& fields) {
    ByteWriter matrix;
    for (const auto& [first, second] : fields.matrix) {
        writeValue(matrix, fields.valueFormat1, first);
        writeValue(matrix, fields.valueFormat2, second);
    }
    const std::size_t coverageOffset = 16 + matrix.bytes.size();
    const std::size_t classDef1Offset = coverageOffset + fields.coverage.size();
    const std::size_t classDef2Offset = classDef1Offset + fields.classDef1.size();
    ByteWriter writer;
    writer.u16(2).u16(static_cast<std::uint16_t>(coverageOffset)).u16(fields.valueFormat1).u16(fields.valueFormat2);
    writer.u16(static_cast<std::uint16_t>(classDef1Offset)).u16(static_cast<std::uint16_t>(classDef2Offset));
    writer.u16(fields.class1Count).u16(fields.class2Count);
    append(writer.bytes, matrix.bytes);
    append(writer.bytes, fields.coverage);
    append(writer.bytes, fields.classDef1);
    append(writer.bytes, fields.classDef2);
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#lookup-type-1-subtable-single-substitution
std::vector<std::uint8_t> singleSubstFormat1(const std::vector<std::uint8_t>& coverage, std::int16_t deltaGlyphID) {
    ByteWriter writer;
    writer.u16(1).u16(6).i16(deltaGlyphID);
    append(writer.bytes, coverage);
    return writer.bytes;
}

std::vector<std::uint8_t> singleSubstFormat2(const std::vector<std::uint8_t>& coverage,
                                             const std::vector<std::uint16_t>& substitutes) {
    ByteWriter writer;
    writer.u16(2).u16(static_cast<std::uint16_t>(6 + 2 * substitutes.size()));
    writer.u16(static_cast<std::uint16_t>(substitutes.size()));
    for (std::uint16_t glyph : substitutes) {
        writer.u16(glyph);
    }
    append(writer.bytes, coverage);
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#lookup-type-4-subtable-ligature-substitution
std::vector<std::uint8_t> ligatureSubstFormat1(const std::vector<std::uint8_t>& coverage,
                                               const std::vector<std::vector<LigatureEntry>>& sets) {
    std::vector<std::vector<std::uint8_t>> setTables;
    for (const auto& set : sets) {
        ByteWriter ligatures;
        std::vector<std::size_t> offsets;
        const std::size_t setHeaderSize = 2 + 2 * set.size();
        for (const LigatureEntry& entry : set) {
            offsets.push_back(setHeaderSize + ligatures.bytes.size());
            const auto count = static_cast<std::uint16_t>(entry.laterComponents.size() + 1);
            ligatures.u16(entry.glyph).u16(entry.componentCount.value_or(count));
            for (std::uint16_t component : entry.laterComponents) {
                ligatures.u16(component);
            }
        }
        ByteWriter table;
        table.u16(static_cast<std::uint16_t>(set.size()));
        for (std::size_t offset : offsets) {
            table.u16(static_cast<std::uint16_t>(offset));
        }
        append(table.bytes, ligatures.bytes);
        setTables.push_back(table.bytes);
    }
    const std::size_t headerSize = 6 + 2 * sets.size();
    ByteWriter writer;
    writer.u16(1).u16(static_cast<std::uint16_t>(headerSize)).u16(static_cast<std::uint16_t>(sets.size()));
    std::size_t setOffset = headerSize + coverage.size();
    for (const auto& table : setTables) {
        writer.u16(static_cast<std::uint16_t>(setOffset));
        setOffset += table.size();
    }
    append(writer.bytes, coverage);
    for (const auto& table : setTables) {
        append(writer.bytes, table);
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#lookup-type-2-subtable-multiple-substitution
std::vector<std::uint8_t> multipleSubstFormat1(const std::vector<std::uint8_t>& coverage,
                                               const std::vector<std::vector<std::uint16_t>>& sequences) {
    const std::size_t headerSize = 6 + 2 * sequences.size();
    ByteWriter writer;
    writer.u16(1).u16(static_cast<std::uint16_t>(headerSize)).u16(static_cast<std::uint16_t>(sequences.size()));
    std::size_t sequenceOffset = headerSize + coverage.size();
    for (const auto& sequence : sequences) {
        writer.u16(static_cast<std::uint16_t>(sequenceOffset));
        sequenceOffset += 2 + 2 * sequence.size();
    }
    append(writer.bytes, coverage);
    for (const auto& sequence : sequences) {
        writer.u16(static_cast<std::uint16_t>(sequence.size()));
        for (std::uint16_t glyph : sequence) {
            writer.u16(glyph);
        }
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/kern and Apple's
// (https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6kern.html): each subtable's header, then
// format 0's nPairs, searchRange, entrySelector, rangeShift (written zero: no reader of ours uses them) and pairs.
FontTable kernTable(const std::vector<KernSubtableFields>& subtables, bool apple) {
    ByteWriter writer;
    if (apple) {
        writer.u32(0x00010000).u32(static_cast<std::uint32_t>(subtables.size()));
    } else {
        writer.u16(0).u16(static_cast<std::uint16_t>(subtables.size()));
    }
    for (const KernSubtableFields& subtable : subtables) {
        ByteWriter body;
        if (subtable.format == 0) {
            body.u16(static_cast<std::uint16_t>(subtable.pairs.size())).zeros(6);
            for (const KernPair& pair : subtable.pairs) {
                body.u16(pair.left).u16(pair.right).i16(pair.value);
            }
        } else {
            body.bytes = subtable.otherFormat;
        }
        const std::size_t headerSize = apple ? 8 : 6;
        const std::uint32_t length =
            subtable.length.value_or(static_cast<std::uint32_t>(headerSize + body.bytes.size()));
        if (apple) {
            writer.u32(length).u8(subtable.coverage).u8(subtable.format).u16(0);
        } else {
            writer.u16(0).u16(static_cast<std::uint16_t>(length)).u8(subtable.format).u8(subtable.coverage);
        }
        append(writer.bytes, body.bytes);
    }
    return {.tag = "kern", .bytes = writer.bytes};
}

std::vector<FontTable> minimalFont() {
    return {headTable(), hheaTable(), maxpTable()};
}

std::vector<FontTable> withTable(std::vector<FontTable> tables, FontTable table) {
    auto sameOrAfter = std::ranges::find_if(tables, [&](const FontTable& other) { return other.tag >= table.tag; });
    if (sameOrAfter != tables.end() && sameOrAfter->tag == table.tag) {
        *sameOrAfter = std::move(table);
    } else {
        tables.insert(sameOrAfter, std::move(table));
    }
    return tables;
}

std::vector<FontTable> withoutTable(std::vector<FontTable> tables, std::string_view tag) {
    std::erase_if(tables, [&](const FontTable& table) { return table.tag == tag; });
    return tables;
}

std::vector<FontTable> tablesOf(const std::vector<std::uint8_t>& fontBytes) {
    const auto font = text::openFont(base::ByteView(fontBytes));
    if (!font) {
        throw std::invalid_argument("tablesOf: the font does not open");
    }
    std::vector<FontTable> tables;
    for (const text::TableRecord& record : font->directory.records) {
        const auto start = fontBytes.begin() + static_cast<std::ptrdiff_t>(record.offset);
        tables.push_back(
            {.tag = text::tagName(record.tag), .bytes = {start, start + static_cast<std::ptrdiff_t>(record.length)}});
    }
    return tables;
}

} // namespace test
