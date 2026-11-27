"""Tests of tools/generate_unicode.py's reading of UCD range files and the names it writes. The tries it makes are
checked by the C++ tests, every code point: tests/code_point_trie_test.cpp and tests/unicode_properties_test.cpp.

Run from the repo root: python -I tools/test_generate_unicode.py
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_unicode  # noqa: E402
from generate_unicode import GenerateError  # noqa: E402

HEADER = "# @missing: 0000..10FFFF; Other\n"


def parse(text):
    return generate_unicode.enumerated_ranges(text, "test.txt")


def parse_binary(text, property_name):
    return generate_unicode.binary_ranges(text, "test.txt", property_name)


class Reading(unittest.TestCase):
    def test_ranges_single_code_points_and_comments(self):
        ranges = parse(HEADER + "# a comment line\n\n0041..005A ; Upper # letters\n10FFFF;Last\n")
        self.assertEqual(ranges, [(0, 0x10FFFF, "Other"), (0x41, 0x5A, "Upper"), (0x10FFFF, 0x10FFFF, "Last")])

    # @missing lines come first, in file order, wherever they stand.
    def test_missing_lines_first(self):
        ranges = parse(HEADER + "0041 ; Upper\n# @missing: 0040..0045; Wide\n")
        self.assertEqual([name for _, _, name in ranges], ["Other", "Wide", "Upper"])

    def test_value_names_in_first_order(self):
        ranges = parse(HEADER + "0041 ; B\n0042 ; A\n0043 ; B\n")
        self.assertEqual(generate_unicode.value_names(ranges), ["Other", "B", "A"])

    # A file without @missing lines, as DerivedGeneralCategory.txt, lists every code point itself.
    def test_every_code_point_listed(self):
        ranges = parse("0000..0040 ; Cc\n0041..10FFFF ; Lu\n")
        self.assertEqual(generate_unicode.value_names(ranges), ["Cc", "Lu"])

    def test_camel_case(self):
        self.assertEqual(generate_unicode.camel_case("unicode_test_values", capitalize_first=True), "UnicodeTestValues")
        self.assertEqual(generate_unicode.camel_case("line_break", capitalize_first=False), "lineBreak")


# One binary property out of a file naming several, as emoji-data.txt: its lines are Yes, every other code point No.
class Binary(unittest.TestCase):
    TEXT = "00A9 ; Extended_Pictographic # (c)\n0023 ; Emoji\n1F000..1F0FF ; Extended_Pictographic\n"

    def test_only_that_property(self):
        ranges = parse_binary(self.TEXT, "Extended_Pictographic")
        self.assertEqual(ranges, [(0, 0x10FFFF, "No"), (0xA9, 0xA9, "Yes"), (0x1F000, 0x1F0FF, "Yes")])
        self.assertEqual(generate_unicode.value_names(ranges), ["No", "Yes"])

    # DerivedCoreProperties.txt also lists an enumerated property, in three fields, with an @missing line of its own.
    def test_enumerated_lines_left_out(self):
        text = "# @missing: 0000..10FFFF; InCB; None\n00AD ; Default_Ignorable_Code_Point\n094D ; InCB; Linker\n"
        ranges = parse_binary(text, "Default_Ignorable_Code_Point")
        self.assertEqual(ranges, [(0, 0x10FFFF, "No"), (0xAD, 0xAD, "Yes")])

    # A misspelt property would give a table of No everywhere.
    def test_property_not_in_the_file(self):
        with self.assertRaises(GenerateError):
            parse_binary(self.TEXT, "Extended_Pictograph")


# The names the C++ uses: a function a property, the enumerators spelt as the file spells its values (rule 4).
class Header(unittest.TestCase):
    def test_enumerated(self):
        header = generate_unicode.write_header("line_break", ["XX", "AL", "ZWJ"], "LineBreak.txt", binary=False)
        self.assertIn("enum class LineBreak : std::uint8_t {\n    XX,\n    AL,\n    ZWJ,\n};", header)
        self.assertIn("inline LineBreak lineBreak(char32_t codePoint) {", header)
        self.assertIn('lineBreakNames{"XX", "AL", "ZWJ"}', header)
        self.assertIn("inline std::string_view nameOf(LineBreak value) {", header)

    def test_binary(self):
        header = generate_unicode.write_header("extended_pictographic", ["No", "Yes"], "emoji-data.txt", binary=True)
        self.assertIn("inline bool isExtendedPictographic(char32_t codePoint) {", header)
        self.assertNotIn("enum class", header)


# A numeric property, as DerivedCombiningClass.txt: numbers stored as they are, @missing's name read as its number.
class Numeric(unittest.TestCase):
    NUMBERS = {"NR": 0, "Not_Reordered": 0, "A": 230, "Above": 230}

    def parse(self, text):
        return generate_unicode.numeric_ranges(text, "test.txt", self.NUMBERS)

    def test_numbers_and_missing_name(self):
        ranges = self.parse("# @missing: 0000..10FFFF; Not_Reordered\n0300..0314 ; 230 # marks\n0316 ; 220\n")
        self.assertEqual(ranges, [(0, 0x10FFFF, 0), (0x300, 0x314, 230), (0x316, 0x316, 220)])

    def test_value_numbers(self):
        text = "ccc;   0; NR    ; Not_Reordered\nccc; 230; A ; Above\nxx ; 7 ; Seven\ngc ; Lu ; Uppercase_Letter\n"
        self.assertEqual(generate_unicode.value_numbers(text, "ccc"), self.NUMBERS)

    def test_property_not_in_aliases(self):
        with self.assertRaises(GenerateError):
            generate_unicode.value_numbers("gc ; Lu ; Uppercase_Letter\n", "ccc")

    # The trie stores a byte a code point.
    def test_past_a_byte(self):
        with self.assertRaises(GenerateError):
            self.parse("# @missing: 0000..10FFFF; NR\n0300 ; 256\n")

    def test_name_not_a_value(self):
        with self.assertRaises(GenerateError):
            self.parse("# @missing: 0000..10FFFF; Below\n")

    def test_header(self):
        header = generate_unicode.write_header("canonical_combining_class", [], "x.txt", binary=False, numeric=True)
        self.assertIn("inline std::uint8_t canonicalCombiningClass(char32_t codePoint) {", header)
        self.assertNotIn("enum class", header)


class Refused(unittest.TestCase):
    def assert_refused(self, text):
        with self.assertRaises(GenerateError):
            parse(text)

    def test_code_point_left_out(self):
        self.assert_refused("0000..0040 ; Cc\n0042..10FFFF ; Lu\n")

    def test_missing_line_not_covering_everything(self):
        self.assert_refused("# @missing: 0000..FFFF; Other\n")

    def test_past_the_last_code_point(self):
        self.assert_refused(HEADER + "110000 ; Upper\n")

    def test_backwards_range(self):
        self.assert_refused(HEADER + "005A..0041 ; Upper\n")

    def test_not_hex(self):
        self.assert_refused(HEADER + "00G1 ; Upper\n")

    def test_lowercase_hex(self):
        self.assert_refused(HEADER + "00e9 ; Upper\n")

    def test_no_value(self):
        self.assert_refused(HEADER + "0041 ;\n")

    def test_extra_field(self):
        self.assert_refused(HEADER + "0041 ; Upper ; More\n")

    # Values become C++ enumerators as written, so each must be a name.
    def test_value_not_a_name(self):
        self.assert_refused(HEADER + "0041 ; Upper Case\n")


if __name__ == "__main__":
    unittest.main()
