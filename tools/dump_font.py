"""Writes what fontTools reads in a font as plain text, one fact a line: the answers the C++ font tests compare their
parser against (docs/research/FONTS.md).

The build runs it for each test font (tests/CMakeLists.txt):
    python -I tools/dump_font.py <fontTools folder> <font> <out.txt>
The fontTools folder is the one tools/fetch_fonttools.py fills. Each line is "<table> <field> <value>", fields named
as the spec names them; a table's records are 'table "<tag>" checksum 0x... offset ... length ...', the tag quoted
since tags may end in spaces ("cvt "). The cmap has lines of its own: "cmap-subtable platform 3 encoding 1 format 4"
a subtable, then "cmap-map 3 1 0041 36" a character it maps, the code in hex, the glyph by number. Each glyph has
"glyph-metrics 36 advance 1401 lsb 16 contours 2 points 34" and "glyph-path 36 M 0 0 L 10 0 Q 5 5 10 10 Z".
Kerning: 'gpos-kern-script "latn" lookups 14 15' a script, the tag quoted, "gpos-lookup 14 type 2 flag 0 subtables 1" a lookup, then
"gpos-pair 14 36 57 first 0 0 -76 0 second 0 0 0 0" each pair it moves (x and y placement, x and y advance of each
glyph); "gdef-class 120 3" a glyph's GDEF class; "kern-table version 0", "kern-subtable 0 coverage 1 format 0" and
"kern-pair 0 36 57 -76" for the kern table.
GSUB's contextual subtables (types 5 and 6, formats 1 and 2): "gsub-context 3 0 type 6 format 2 sets 5" a lookup's
subtable, then "gsub-context-covered 3 0 36 37" its Coverage's glyphs in Coverage order, "gsub-context-class 3 0 input
36 1" a glyph's class in format 2's ClassDefs (backtrack, input, lookahead; a context subtable's one is input), and
"gsub-context-rule 3 0 1 backtrack 2 input 1 lookahead records 0:12" each rule of the set at that index (format 1's
Coverage index, format 2's class) in order: glyphs or classes, the input past its first, and sequenceIndex:lookup.
"""

import sys
from pathlib import Path

HEAD_FIELDS = ("unitsPerEm", "indexToLocFormat", "xMin", "yMin", "xMax", "yMax", "macStyle", "lowestRecPPEM")

# fontTools calls hhea's ascender and descender ascent and descent; the dump keeps the spec's names.
HHEA_FIELDS = {"ascender": "ascent", "descender": "descent", "lineGap": "lineGap",
               "advanceWidthMax": "advanceWidthMax", "numberOfHMetrics": "numberOfHMetrics"}

# Only version 1.0, for TrueType outlines, has the maxima; version 0.5 (CFF) has the glyph count alone.
MAXP_VERSION_1_FIELDS = ("maxPoints", "maxContours", "maxCompositePoints", "maxCompositeContours",
                         "maxComponentDepth")

OS2_FIELDS = ("usWeightClass", "usWidthClass", "fsSelection", "sTypoAscender", "sTypoDescender", "sTypoLineGap",
              "usWinAscent", "usWinDescent")
# Fields version 2 added.
OS2_VERSION_2_FIELDS = ("sxHeight", "sCapHeight")


def use_fonttools(folder):
    """Puts the fetched fontTools first on the import path: -I leaves out whatever the machine has installed."""
    sys.path.insert(0, str(folder))


def directory_lines(font):
    reader = font.reader
    # fontTools keeps the version as a Tag, a str of one character a byte.
    version = int.from_bytes(str(reader.sfntVersion).encode("latin-1"), "big")
    lines = [f"sfnt version 0x{version:08X} tables {len(reader.tables)}"]
    for tag in sorted(reader.tables):
        entry = reader.tables[tag]
        lines.append(f'table "{tag}" checksum 0x{entry.checkSum:08X} offset {entry.offset} length {entry.length}')
    return lines


def head_lines(font):
    head = font["head"]
    return [f"head {field} {getattr(head, field)}" for field in HEAD_FIELDS]


def hhea_lines(font):
    hhea = font["hhea"]
    return [f"hhea {name} {getattr(hhea, attribute)}" for name, attribute in HHEA_FIELDS.items()]


def maxp_lines(font):
    maxp = font["maxp"]
    lines = [f"maxp version 0x{maxp.tableVersion:08X}", f"maxp numGlyphs {maxp.numGlyphs}"]
    if maxp.tableVersion >= 0x00010000:
        lines += [f"maxp {field} {getattr(maxp, field)}" for field in MAXP_VERSION_1_FIELDS]
    return lines


def os2_lines(font):
    if "OS/2" not in font:
        return []
    os2 = font["OS/2"]
    fields = OS2_FIELDS + (OS2_VERSION_2_FIELDS if os2.version >= 2 else ())
    return [f"OS/2 version {os2.version}"] + [f"OS/2 {field} {getattr(os2, field)}" for field in fields]


def cmap_lines(font):
    """Every subtable, of any format, then its characters: the tests check each subtable of a format they read, not
    only the one a font would pick."""
    lines = []
    for subtable in font["cmap"].tables:
        platform, encoding = subtable.platformID, subtable.platEncID
        lines.append(f"cmap-subtable platform {platform} encoding {encoding} format {subtable.format}")
        for code, glyph_name in subtable.cmap.items():
            lines.append(f"cmap-map {platform} {encoding} {code:04X} {font.getGlyphID(glyph_name)}")
    return lines


def number_text(value):
    """A coordinate as written: whole numbers without a decimal point, others as Python's shortest exact form."""
    return str(int(value)) if value == int(value) else repr(float(value))


def path_words(glyph, glyf):
    """The glyph's path as fontTools' BasePen splits it: M and L a point, Q a control point and an end (the implied
    on-curve points between off-curve points made explicit), Z a close. The pen is defined here, as fontTools is
    importable only once use_fonttools has run."""
    from fontTools.pens.basePen import BasePen

    class Recorder(BasePen):
        def __init__(self):
            super().__init__(glyphSet=None)
            self.words = []

        def add(self, letter, *points):
            self.words.append(letter)
            for x, y in points:
                self.words += [number_text(x), number_text(y)]

        def _moveTo(self, point):
            self.add("M", point)

        def _lineTo(self, point):
            self.add("L", point)

        def _qCurveToOne(self, control, point):
            self.add("Q", control, point)

        def _curveToOne(self, first, second, point):
            raise ValueError("a cubic curve in a TrueType glyph")

        def _closePath(self):
            self.add("Z")

        def _endPath(self):
            raise ValueError("an open path in a TrueType glyph")

    pen = Recorder()
    glyph.draw(pen, glyf)
    return pen.words


def glyph_lines(font):
    """Each glyph's advance and side bearing (hmtx), its contours and points with every component flattened, and its
    path: the flattened points drawn by fontTools' own simple-glyph drawing, since its composite drawing cannot place
    components by matching points."""
    from fontTools.ttLib.tables._g_l_y_f import Glyph

    glyf = font["glyf"]
    metrics = font["hmtx"].metrics
    lines = []
    for glyph_id, name in enumerate(font.getGlyphOrder()):
        coordinates, end_points, flags = glyf[name].getCoordinates(glyf)
        advance, left_side_bearing = metrics[name]
        lines.append(f"glyph-metrics {glyph_id} advance {advance} lsb {left_side_bearing} contours {len(end_points)} "
                     f"points {len(coordinates)}")
        flattened = Glyph()
        flattened.numberOfContours = len(end_points)
        flattened.coordinates = coordinates
        flattened.endPtsOfContours = list(end_points)
        flattened.flags = flags
        lines.append(" ".join([f"glyph-path {glyph_id}"] + path_words(flattened, glyf)))
    return lines


VALUE_FIELDS = ("XPlacement", "YPlacement", "XAdvance", "YAdvance")
NO_ADJUSTMENT = (0, 0, 0, 0)


def kern_lookups(gpos, script_record):
    """The lookups the script's default language system runs for feature kern, every such feature joined, in
    LookupList order, each once: the order lookups run in."""
    language = script_record.Script.DefaultLangSys
    if language is None:
        return []
    features = gpos.FeatureList.FeatureRecord
    indices = set()
    for feature_index in language.FeatureIndex:
        if features[feature_index].FeatureTag == "kern":
            indices.update(features[feature_index].Feature.LookupListIndex)
    return sorted(indices)


def resolved_subtables(lookup, extension_type):
    """The lookup's type and subtables, an extension's (GPOS type 9, GSUB 7) replaced by the subtable it points to."""
    if lookup.LookupType != extension_type:
        return lookup.LookupType, list(lookup.SubTable)
    subtables = [extension.ExtSubTable for extension in lookup.SubTable]
    return lookup.SubTable[0].ExtensionLookupType, subtables


def adjustment(value):
    """A ValueRecord's four numbers; a field its format leaves out, or no record at all, is 0. Device tables are not
    read."""
    return tuple(getattr(value, field, 0) or 0 for field in VALUE_FIELDS)


def pair_adjustments(font, subtables):
    """Every pair the lookup kerns, {(left, right): (first, second)} by glyph number, as HarfBuzz applies one: the
    first subtable that matches the pair decides. Format 1 matches a second glyph its PairSet lists; format 2 any
    second glyph once the first is covered, unlisted glyphs being class 0, unless a class is past the matrix."""
    glyph_count = len(font.getGlyphOrder())
    decided = {}
    # First glyphs a format 2 subtable has decided for every second glyph.
    decided_whole = set()
    for subtable in subtables:
        covered = [font.getGlyphID(name) for name in subtable.Coverage.glyphs]
        if subtable.Format == 1:
            for left, pair_set in zip(covered, subtable.PairSet):
                if left in decided_whole:
                    continue
                for record in pair_set.PairValueRecord:
                    key = (left, font.getGlyphID(record.SecondGlyph))
                    decided.setdefault(key, (adjustment(record.Value1), adjustment(record.Value2)))
            continue
        second_classes = [0] * glyph_count
        for name, class_value in subtable.ClassDef2.classDefs.items():
            second_classes[font.getGlyphID(name)] = class_value
        first_classes = subtable.ClassDef1.classDefs
        for left in covered:
            first_class = first_classes.get(font.getGlyphOrder()[left], 0)
            if left in decided_whole or first_class >= subtable.Class1Count:
                continue
            row = subtable.Class1Record[first_class].Class2Record
            whole = True
            for right, second_class in enumerate(second_classes):
                if second_class >= subtable.Class2Count:
                    whole = False
                    continue
                record = row[second_class]
                decided.setdefault((left, right), (adjustment(record.Value1), adjustment(record.Value2)))
            if whole:
                decided_whole.add(left)
    return decided


def gpos_lines(font):
    """Each script's kern lookups, then each such lookup with every pair it moves; pairs of zero are left out."""
    if "GPOS" not in font:
        return []
    gpos = font["GPOS"].table
    lines = []
    used = set()
    for script_record in gpos.ScriptList.ScriptRecord:
        lookups = kern_lookups(gpos, script_record)
        used.update(lookups)
        # Quoted, as tags may end in spaces ("lao ").
        lines.append(f'gpos-kern-script "{script_record.ScriptTag}" lookups ' + " ".join(map(str, lookups)))
    for index in sorted(used):
        lookup = gpos.LookupList.Lookup[index]
        lookup_type, subtables = resolved_subtables(lookup, 9)
        lines.append(f"gpos-lookup {index} type {lookup_type} flag {lookup.LookupFlag} subtables {len(subtables)}")
        if lookup_type != 2:
            continue
        for (left, right), (first, second) in sorted(pair_adjustments(font, subtables).items()):
            if first != NO_ADJUSTMENT or second != NO_ADJUSTMENT:
                lines.append(f"gpos-pair {index} {left} {right} first {' '.join(map(str, first))} "
                             f"second {' '.join(map(str, second))}")
    return lines


def gdef_lines(font):
    """GDEF's class of each glyph it lists (1 base, 2 ligature, 3 mark, 4 component), the classes lookups skip by."""
    if "GDEF" not in font or font["GDEF"].table.GlyphClassDef is None:
        return []
    classes = font["GDEF"].table.GlyphClassDef.classDefs
    return [f"gdef-class {glyph} {value}"
            for glyph, value in sorted((font.getGlyphID(name), value) for name, value in classes.items())]


def kern_lines(font):
    """The kern table's version and each subtable's coverage flags (Microsoft's low byte or Apple's high byte, as
    fontTools keeps them), then every pair of a format 0 subtable."""
    if "kern" not in font:
        return []
    kern = font["kern"]
    # fontTools keeps Apple's version as 1.0, a float.
    lines = [f"kern-table version {int(kern.version)}"]
    for index, subtable in enumerate(kern.kernTables):
        lines.append(f"kern-subtable {index} coverage {subtable.coverage} format {subtable.format}")
        if subtable.format != 0:
            continue
        pairs = sorted((font.getGlyphID(left), font.getGlyphID(right), value)
                       for (left, right), value in subtable.kernTable.items())
        lines += [f"kern-pair {index} {left} {right} {value}" for left, right, value in pairs]
    return lines


# fontTools' names for a contextual subtable's rule sets and rules, by (chained, format), and for a rule's input.
CONTEXT_NAMES = {
    (False, 1): ("SubRuleSet", "SubRule", "Input"),
    (False, 2): ("SubClassSet", "SubClassRule", "Class"),
    (True, 1): ("ChainSubRuleSet", "ChainSubRule", "Input"),
    (True, 2): ("ChainSubClassSet", "ChainSubClassRule", "Input"),
}


def context_class_lines(font, prefix, subtable, chained):
    """Each glyph format 2's ClassDefs give a class; a null ClassDef lists none."""
    named = (("backtrack", "BacktrackClassDef"), ("input", "InputClassDef"), ("lookahead", "LookAheadClassDef"))
    if not chained:
        named = (("input", "ClassDef"),)
    lines = []
    for sequence, name in named:
        class_def = getattr(subtable, name)
        classes = class_def.classDefs if class_def is not None else {}
        lines += [f"{prefix.replace('gsub-context', 'gsub-context-class')} {sequence} {glyph} {value}"
                  for glyph, value in sorted((font.getGlyphID(glyph), value) for glyph, value in classes.items())]
    return lines


def context_rule_line(font, prefix, set_index, rule, chained, format, input_name):
    """One rule: format 1's glyphs by number, format 2's classes; a context rule has no backtrack or lookahead."""
    def values(items):
        return " ".join(str(font.getGlyphID(item) if format == 1 else item) for item in items)
    backtrack = values(rule.Backtrack) if chained else ""
    lookahead = values(rule.LookAhead) if chained else ""
    records = " ".join(f"{record.SequenceIndex}:{record.LookupListIndex}" for record in rule.SubstLookupRecord)
    words = [f"{prefix.replace('gsub-context', 'gsub-context-rule')} {set_index}", "backtrack", backtrack, "input",
             values(getattr(rule, input_name)), "lookahead", lookahead, "records", records]
    return " ".join(word for word in words if word)


def gsub_context_lines(font):
    """Every GSUB lookup's contextual subtables of formats 1 and 2, whatever features name them: the reader's oracle.
    Format 3 is written by no test font's GSUB, so meeting one stops the dump rather than leave it out unseen."""
    if "GSUB" not in font or font["GSUB"].table.LookupList is None:
        return []
    lines = []
    for index, lookup in enumerate(font["GSUB"].table.LookupList.Lookup):
        lookup_type, subtables = resolved_subtables(lookup, 7)
        if lookup_type not in (5, 6):
            continue
        chained = lookup_type == 6
        for subtable_index, subtable in enumerate(subtables):
            if subtable.Format not in (1, 2):
                raise ValueError(f"GSUB lookup {index}: a format {subtable.Format} contextual subtable, not dumped")
            set_name, rule_name, input_name = CONTEXT_NAMES[(chained, subtable.Format)]
            sets = getattr(subtable, set_name)
            prefix = f"gsub-context {index} {subtable_index}"
            lines.append(f"{prefix} type {lookup_type} format {subtable.Format} sets {len(sets)}")
            covered = " ".join(str(font.getGlyphID(glyph)) for glyph in subtable.Coverage.glyphs)
            lines.append(f"{prefix.replace('gsub-context', 'gsub-context-covered')} {covered}".rstrip())
            if subtable.Format == 2:
                lines += context_class_lines(font, prefix, subtable, chained)
            for set_index, rule_set in enumerate(sets):
                for rule in getattr(rule_set, rule_name) if rule_set is not None else []:
                    lines.append(context_rule_line(font, prefix, set_index, rule, chained, subtable.Format,
                                                   input_name))
    return lines


def dump_lines(path):
    from fontTools import version
    from fontTools.ttLib import TTFont

    lines = [f"# {Path(path).name}, read by fontTools {version}"]
    # Lazy: a table is read when asked for, so the file stays open until the with ends.
    with TTFont(str(path), lazy=True) as font:
        for part in (directory_lines, head_lines, hhea_lines, maxp_lines, os2_lines, cmap_lines, glyph_lines,
                     gpos_lines, gdef_lines, kern_lines, gsub_context_lines):
            lines += part(font)
    return lines


def main(arguments):
    if len(arguments) != 3:
        print("usage: dump_font.py <fontTools folder> <font> <out.txt>", file=sys.stderr)
        return 2
    fonttools_folder, font_path, out_path = (Path(argument) for argument in arguments)
    use_fonttools(fonttools_folder)
    lines = dump_lines(font_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
