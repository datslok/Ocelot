"""Tests of tools/dump_font.py, which writes what fontTools reads in a font as the C++ font tests' answers.

Run from the repo root after a configure, which fetches fontTools: python -I tools/test_dump_font.py
(docs/architecture/build.md).
"""

import array
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import dump_font  # noqa: E402

FONTTOOLS_FOLDER = TOOLS_FOLDER.parent / "build" / "third_party" / "fonttools"
if not (FONTTOOLS_FOLDER / "fontTools").is_dir():
    sys.exit(f"{FONTTOOLS_FOLDER} is missing: run cmake --preset debug first, which fetches fontTools")
dump_font.use_fonttools(FONTTOOLS_FOLDER)

from fontTools.fontBuilder import FontBuilder  # noqa: E402
from fontTools.pens.ttGlyphPen import TTGlyphPen  # noqa: E402
from fontTools.ttLib import newTable  # noqa: E402


def build_font(path, os2_version=4, maxp_version=0x00010000, characters=None):
    """A two-glyph TrueType font at path, its values chosen so no two fields share one; with a "cvt " table, whose tag
    ends in a space. characters maps code points to "A"; past U+FFFF, fontTools adds a format 12 subtable."""
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder([".notdef", "A"])
    builder.setupCharacterMap(characters or {0x41: "A"})
    pen = TTGlyphPen(None)
    pen.moveTo((10, 0))
    pen.lineTo((510, 0))
    pen.lineTo((510, 700))
    pen.closePath()
    builder.setupGlyf({".notdef": TTGlyphPen(None).glyph(), "A": pen.glyph()})
    builder.setupHorizontalMetrics({".notdef": (500, 0), "A": (600, 10)})
    builder.setupHorizontalHeader(ascent=810, descent=-190, lineGap=33)
    builder.setupOS2(version=os2_version, sTypoAscender=780, sTypoDescender=-220, sTypoLineGap=44, usWinAscent=900,
                     usWinDescent=300, sxHeight=480, sCapHeight=690, usWeightClass=500, fsSelection=0x40)
    builder.setupNameTable({"familyName": "Dump Test", "styleName": "Regular"})
    builder.setupPost()
    cvt = newTable("cvt ")
    cvt.values = array.array("h", [1, 2, 3])
    builder.font["cvt "] = cvt
    builder.font["maxp"].tableVersion = maxp_version
    builder.save(str(path))


def directory_from_bytes(data):
    """The table directory read straight from the file's bytes, not through fontTools: {tag: (checksum, offset,
    length)}."""
    num_tables = struct.unpack_from(">H", data, 4)[0]
    records = {}
    for index in range(num_tables):
        tag, checksum, offset, length = struct.unpack_from(">4sIII", data, 12 + 16 * index)
        records[tag.decode("ascii")] = (checksum, offset, length)
    return records


class DumpTest(unittest.TestCase):
    def dump(self, **options):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        path = folder / "test.ttf"
        build_font(path, **options)
        self.data = path.read_bytes()
        return dump_font.dump_lines(path)


class Directory(DumpTest):
    # One line for the header, then one a table with the checksum, offset and length the file's directory holds.
    def test_tables_match_the_bytes(self):
        lines = self.dump()
        records = directory_from_bytes(self.data)
        self.assertIn(f"sfnt version 0x00010000 tables {len(records)}", lines)
        for tag, (checksum, offset, length) in records.items():
            self.assertIn(f'table "{tag}" checksum 0x{checksum:08X} offset {offset} length {length}', lines, tag)
        self.assertEqual(sum(line.startswith("table ") for line in lines), len(records))

    # The first line names the font and fontTools' version, never the folder it was read from.
    def test_first_line_names_font_and_version(self):
        lines = self.dump()
        self.assertTrue(lines[0].startswith("# test.ttf, read by fontTools "), lines[0])
        self.assertNotIn("/", lines[0])
        self.assertNotIn("\\", lines[0])


class FixedTables(DumpTest):
    def test_head(self):
        lines = self.dump()
        self.assertIn("head unitsPerEm 1000", lines)
        self.assertIn("head indexToLocFormat 0", lines)
        self.assertIn("head xMax 510", lines)
        self.assertIn("head yMax 700", lines)

    # The spec's names, ascender and descender, where fontTools says ascent and descent.
    def test_hhea(self):
        lines = self.dump()
        self.assertIn("hhea ascender 810", lines)
        self.assertIn("hhea descender -190", lines)
        self.assertIn("hhea lineGap 33", lines)
        self.assertIn("hhea advanceWidthMax 600", lines)
        self.assertIn("hhea numberOfHMetrics 2", lines)

    def test_maxp(self):
        lines = self.dump()
        self.assertIn("maxp version 0x00010000", lines)
        self.assertIn("maxp numGlyphs 2", lines)
        self.assertIn("maxp maxPoints 3", lines)
        self.assertIn("maxp maxContours 1", lines)

    # Version 0.5, for CFF fonts, holds only the glyph count.
    def test_maxp_version_half(self):
        lines = self.dump(maxp_version=0x00005000)
        self.assertIn("maxp version 0x00005000", lines)
        self.assertIn("maxp numGlyphs 2", lines)
        self.assertFalse(any(line.startswith("maxp maxPoints") for line in lines))

    def test_os2(self):
        lines = self.dump()
        self.assertIn("OS/2 version 4", lines)
        self.assertIn("OS/2 usWeightClass 500", lines)
        self.assertIn("OS/2 fsSelection 64", lines)
        self.assertIn("OS/2 sTypoAscender 780", lines)
        self.assertIn("OS/2 sTypoDescender -220", lines)
        self.assertIn("OS/2 sTypoLineGap 44", lines)
        self.assertIn("OS/2 usWinAscent 900", lines)
        self.assertIn("OS/2 usWinDescent 300", lines)
        self.assertIn("OS/2 sxHeight 480", lines)
        self.assertIn("OS/2 sCapHeight 690", lines)

    # sxHeight and sCapHeight arrived in version 2: a version 1 table has none.
    def test_os2_version_1(self):
        lines = self.dump(os2_version=1)
        self.assertIn("OS/2 version 1", lines)
        self.assertFalse(any(line.startswith("OS/2 sxHeight") for line in lines))


class CharacterMaps(DumpTest):
    # Each subtable named once, then a line a character it maps, its glyph by number, codes in hex as U+ writes them.
    def test_format_4(self):
        lines = self.dump(characters={0x41: "A", 0xE9: "A"})
        self.assertIn("cmap-subtable platform 3 encoding 1 format 4", lines)
        self.assertIn("cmap-map 3 1 0041 1", lines)
        self.assertIn("cmap-map 3 1 00E9 1", lines)

    # Past U+FFFF, the 32-bit subtable (3, 10), format 12, with codes of five hex digits.
    def test_format_12(self):
        lines = self.dump(characters={0x41: "A", 0x1F643: "A"})
        self.assertIn("cmap-subtable platform 3 encoding 10 format 12", lines)
        self.assertIn("cmap-map 3 10 1F643 1", lines)
        self.assertIn("cmap-map 3 10 0041 1", lines)


def build_glyph_font(path):
    """Glyphs for the path lines: empty, a triangle, a curve through two off-curve points, a contour of off-curve
    points only, whose implied start lands on half units, and a composite of the triangle and the curve."""
    builder = FontBuilder(1000, isTTF=True)
    names = [".notdef", "triangle", "curve", "offCurve", "composite"]
    builder.setupGlyphOrder(names)
    builder.setupCharacterMap({0x41: "triangle"})
    triangle = TTGlyphPen(None)
    triangle.moveTo((10, 0))
    triangle.lineTo((510, 0))
    triangle.lineTo((510, 700))
    triangle.closePath()
    curve = TTGlyphPen(None)
    curve.moveTo((0, 0))
    curve.qCurveTo((100, 200), (300, 200), (400, 0))
    curve.closePath()
    off_curve = TTGlyphPen(None)
    off_curve.qCurveTo((0, 0), (10, 0), (10, 11), (0, 11), None)
    off_curve.closePath()
    # The pen checks each component's name against the glyph set it is given.
    composite = TTGlyphPen({"triangle": None, "curve": None})
    composite.addComponent("triangle", (1, 0, 0, 1, 100, 0))
    composite.addComponent("curve", (1, 0, 0, 1, 0, 50))
    builder.setupGlyf({".notdef": TTGlyphPen(None).glyph(), "triangle": triangle.glyph(), "curve": curve.glyph(),
                       "offCurve": off_curve.glyph(), "composite": composite.glyph()})
    builder.setupHorizontalMetrics({".notdef": (500, 0), "triangle": (600, 10), "curve": (400, 0),
                                    "offCurve": (10, 0), "composite": (700, 0)})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupOS2()
    builder.setupNameTable({"familyName": "Glyph Test", "styleName": "Regular"})
    builder.setupPost()
    builder.save(str(path))


class Glyphs(unittest.TestCase):
    def setUp(self):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        build_glyph_font(folder / "glyphs.ttf")
        self.lines = dump_font.dump_lines(folder / "glyphs.ttf")

    # The advance and side bearing from hmtx; contours and points after flattening.
    def test_metrics(self):
        self.assertIn("glyph-metrics 0 advance 500 lsb 0 contours 0 points 0", self.lines)
        self.assertIn("glyph-metrics 1 advance 600 lsb 10 contours 1 points 3", self.lines)
        self.assertIn("glyph-metrics 4 advance 700 lsb 0 contours 2 points 7", self.lines)

    # A glyph with no contours has a path with no segments.
    def test_empty_path(self):
        self.assertIn("glyph-path 0", self.lines)

    # The closing line back to the start is left to Z, as fontTools draws it.
    def test_lines(self):
        self.assertIn("glyph-path 1 M 10 0 L 510 0 L 510 700 Z", self.lines)

    # Two off-curve points in a row: the on-curve point midway between them made explicit.
    def test_implied_point(self):
        self.assertIn("glyph-path 2 M 0 0 Q 100 200 200 200 Q 300 200 400 0 Z", self.lines)

    # No on-curve point at all: the start is midway between the last and the first, here on a half unit.
    def test_off_curve_only(self):
        self.assertIn("glyph-path 3 M 0 5.5 Q 0 0 5 0 Q 10 0 10 5.5 Q 10 11 5 11 Q 0 11 0 5.5 Z", self.lines)

    # The components' points moved by their offsets, one contour after the other.
    def test_composite(self):
        self.assertIn("glyph-path 4 M 110 0 L 610 0 L 610 700 Z M 0 50 Q 100 250 200 250 Q 300 250 400 50 Z",
                      self.lines)


KERNING_GLYPHS = [".notdef", "A", "B", "C", "D", "acute"]

# Glyph pairs first (format 1), then class pairs (format 2), as feaLib orders one lookup's subtables; a second lookup
# behind an extension, skipping marks.
KERNING_FEATURES = """
languagesystem DFLT dflt;
languagesystem latn dflt;
@LEFT = [A B];
@RIGHT = [C D];
lookup plain {
    pos A C -50;
    pos A D <10 20 30 40>;
    pos @LEFT @RIGHT -7;
} plain;
lookup extended useExtension {
    lookupflag IgnoreMarks;
    pos B A -60;
} extended;
feature kern {
    script latn;
    lookup plain;
    lookup extended;
    script DFLT;
    lookup plain;
} kern;
table GDEF {
    GlyphClassDef [A B C D], , [acute], ;
} GDEF;
"""


def build_kerning_font(path, features=KERNING_FEATURES, kern_pairs=None):
    """Six glyphs kerned by the features given, compiled by fontTools' feaLib; kern_pairs, {(left, right): value} by
    glyph name, adds a kern table of one format 0 subtable."""
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder(KERNING_GLYPHS)
    builder.setupCharacterMap({0x41: "A"})
    builder.setupGlyf({name: TTGlyphPen(None).glyph() for name in KERNING_GLYPHS})
    builder.setupHorizontalMetrics({name: (500, 0) for name in KERNING_GLYPHS})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupOS2()
    builder.setupNameTable({"familyName": "Kerning Test", "styleName": "Regular"})
    builder.setupPost()
    if features:
        builder.addOpenTypeFeatures(features)
    if kern_pairs:
        from fontTools.ttLib.tables._k_e_r_n import KernTable_format_0
        kern = newTable("kern")
        kern.version = 0
        subtable = KernTable_format_0()
        subtable.version = 0
        subtable.format = 0
        subtable.coverage = 1
        subtable.kernTable = dict(kern_pairs)
        kern.kernTables = [subtable]
        builder.font["kern"] = kern
    builder.save(str(path))


class Kerning(unittest.TestCase):
    def dump(self, **options):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        build_kerning_font(folder / "kerning.ttf", **options)
        return dump_font.dump_lines(folder / "kerning.ttf")

    def pairs(self, lines):
        return [line for line in lines if line.startswith("gpos-pair ")]

    # Each script's kern lookups, in LookupList order.
    def test_scripts(self):
        lines = self.dump()
        self.assertIn('gpos-kern-script "latn" lookups 0 1', lines)
        self.assertIn('gpos-kern-script "DFLT" lookups 0', lines)

    # The extension's own type, 2, not 9; the flag as written, IgnoreMarks 8. feaLib gives the glyph pairs a subtable
    # for each value format (x-advance alone, all four), the class pairs a third.
    def test_lookups(self):
        lines = self.dump()
        self.assertIn("gpos-lookup 0 type 2 flag 0 subtables 3", lines)
        self.assertIn("gpos-lookup 1 type 2 flag 8 subtables 1", lines)

    # The glyph pair's subtable comes first, so its value wins over the class pair's.
    def test_first_subtable_wins(self):
        lines = self.dump()
        self.assertIn("gpos-pair 0 1 3 first 0 0 -50 0 second 0 0 0 0", lines)
        self.assertIn("gpos-pair 0 1 4 first 10 20 30 40 second 0 0 0 0", lines)

    # B has no glyph pairs: the class pair kerns it with both glyphs of @RIGHT.
    def test_class_pairs(self):
        lines = self.dump()
        self.assertIn("gpos-pair 0 2 3 first 0 0 -7 0 second 0 0 0 0", lines)
        self.assertIn("gpos-pair 0 2 4 first 0 0 -7 0 second 0 0 0 0", lines)

    # Class 0, the glyphs no class lists, is kerned by nothing here: pairs of zero are left out.
    def test_only_pairs_that_move(self):
        lines = self.dump()
        self.assertEqual(len([line for line in self.pairs(lines) if line.startswith("gpos-pair 0 ")]), 4)

    def test_extension_pairs(self):
        lines = self.dump()
        self.assertEqual([line for line in self.pairs(lines) if line.startswith("gpos-pair 1 ")],
                         ["gpos-pair 1 2 1 first 0 0 -60 0 second 0 0 0 0"])

    # GDEF's classes of the glyphs it lists: 1 base, 3 mark.
    def test_glyph_classes(self):
        lines = self.dump()
        self.assertIn("gdef-class 1 1", lines)
        self.assertIn("gdef-class 5 3", lines)
        self.assertEqual(sum(line.startswith("gdef-class ") for line in lines), 5)

    def test_kern_table(self):
        lines = self.dump(features=None, kern_pairs={("A", "C"): -40, ("B", "A"): 15})
        self.assertIn("kern-table version 0", lines)
        self.assertIn("kern-subtable 0 coverage 1 format 0", lines)
        self.assertIn("kern-pair 0 1 3 -40", lines)
        self.assertIn("kern-pair 0 2 1 15", lines)
        self.assertFalse(any(line.startswith("gpos-") for line in lines))


# Glyph rules feaLib compiles to a chained format 1 subtable, after the single substitution its records name.
CONTEXT_FEATURES = """
lookup TO_D { sub B by D; } TO_D;
feature calt { sub A B' lookup TO_D C; sub D B' lookup TO_D C' D; sub C' lookup TO_D A; } calt;
"""


class Contexts(unittest.TestCase):
    def dump(self, features):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        build_kerning_font(folder / "context.ttf", features=features)
        return dump_font.dump_lines(folder / "context.ttf")

    # The subtable, its Coverage in order, then each set's rules in the font's order: backtrack, the input past its
    # first glyph, lookahead, records.
    def test_format_1(self):
        lines = [line for line in self.dump(CONTEXT_FEATURES) if line.startswith("gsub-")]
        self.assertEqual(lines, [
            "gsub-context 1 0 type 6 format 1 sets 2",
            "gsub-context-covered 1 0 2 3",
            "gsub-context-rule 1 0 0 backtrack 1 input lookahead 3 records 0:0",
            "gsub-context-rule 1 0 0 backtrack 4 input 3 lookahead 4 records 0:0",
            "gsub-context-rule 1 0 1 backtrack input lookahead 1 records 0:0",
        ])

    # A class rule compiles to format 3, which no test font has: the dump stops rather than leave it out unseen.
    def test_format_3_stops(self):
        with self.assertRaises(ValueError):
            self.dump("lookup TO_D { sub B by D; } TO_D; feature calt { sub [A D] B' lookup TO_D C; } calt;")


class Writing(DumpTest):
    # The file holds the lines, LF-ended, so tests on any system read the same bytes.
    def test_writes_lf_lines(self):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        build_font(folder / "test.ttf")
        out = folder / "deeper" / "test.txt"
        dump_font.main([str(FONTTOOLS_FOLDER), str(folder / "test.ttf"), str(out)])
        text = out.read_bytes().decode("utf-8")
        self.assertNotIn("\r", text)
        self.assertEqual(text.splitlines(), dump_font.dump_lines(folder / "test.ttf"))


if __name__ == "__main__":
    unittest.main()
