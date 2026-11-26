"""Tests of tools/generate_unicode.py's reading of UCD range files. What it writes is checked by the C++ test of the
trie it makes, tests/code_point_trie_test.cpp, every code point.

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
    return generate_unicode.parse_ranges(text, "test.txt")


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

    def test_camel_case(self):
        self.assertEqual(generate_unicode.camel_case("unicode_test_values", capitalize_first=True), "UnicodeTestValues")
        self.assertEqual(generate_unicode.camel_case("line_break", capitalize_first=False), "lineBreak")


class Refused(unittest.TestCase):
    def assert_refused(self, text):
        with self.assertRaises(GenerateError):
            parse(text)

    def test_no_missing_line(self):
        self.assert_refused("0041 ; Upper\n")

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


if __name__ == "__main__":
    unittest.main()
