"""Writes what fontTools reads in a font as plain text, one fact a line: the answers the C++ font tests compare their
parser against (docs/research/FONTS.md).

The build runs it for each test font (tests/CMakeLists.txt):
    python -I tools/dump_font.py <fontTools folder> <font> <out.txt>
The fontTools folder is the one tools/fetch_fonttools.py fills. Each line is "<table> <field> <value>", fields named
as the spec names them; a table's records are 'table "<tag>" checksum 0x... offset ... length ...', the tag quoted
since tags may end in spaces ("cvt "). The cmap has lines of its own: "cmap-subtable platform 3 encoding 1 format 4"
a subtable, then "cmap-map 3 1 0041 36" a character it maps, the code in hex, the glyph by number. Each glyph has
"glyph-metrics 36 advance 1401 lsb 16 contours 2 points 34" and "glyph-path 36 M 0 0 L 10 0 Q 5 5 10 10 Z".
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


def dump_lines(path):
    from fontTools import version
    from fontTools.ttLib import TTFont

    lines = [f"# {Path(path).name}, read by fontTools {version}"]
    # Lazy: a table is read when asked for, so the file stays open until the with ends.
    with TTFont(str(path), lazy=True) as font:
        for part in (directory_lines, head_lines, hhea_lines, maxp_lines, os2_lines, cmap_lines, glyph_lines):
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
