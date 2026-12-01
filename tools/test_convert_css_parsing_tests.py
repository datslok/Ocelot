"""Tests of tools/convert_css_parsing_tests.py: each component value's line, nesting, the 2021 tests' items read as
today's draft, and a whole file's lines. What the C++ tokenizer makes of them is tests/css_parsing_tests_test.cpp's.

Run from the repo root: python -I tools/test_convert_css_parsing_tests.py
"""

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import convert_css_parsing_tests as convert  # noqa: E402
from convert_css_parsing_tests import ConvertError  # noqa: E402


class Numbers(unittest.TestCase):
    def test_integers_print_bare(self):
        self.assertEqual(convert.number(12), "12")

    def test_six_significant_digits(self):
        self.assertEqual(convert.number(1.0 / 3), "0.333333")

    def test_large_values_take_an_exponent(self):
        self.assertEqual(convert.number(1e30), "1e+30")

    def test_negative_zero_is_zero(self):
        self.assertEqual(convert.number(-0.0), "0")


class Items(unittest.TestCase):
    def test_simple_tokens_by_their_text(self):
        self.assertEqual(convert.value_lines(" "), ["whitespace"])
        self.assertEqual(convert.value_lines("-->"), ["CDC"])
        self.assertEqual(convert.value_lines("<!--"), ["CDO"])
        self.assertEqual(convert.value_lines(";"), ["semicolon"])

    def test_one_code_point_is_a_delim(self):
        self.assertEqual(convert.value_lines("."), ['delim "."'])

    def test_old_match_tokens_are_two_delims(self):
        self.assertEqual(convert.value_lines("~="), ['delim "~"', 'delim "="'])
        self.assertEqual(convert.value_lines("||"), ['delim "|"', 'delim "|"'])

    def test_named_tokens(self):
        self.assertEqual(convert.value_lines(["ident", "red"]), ['ident "red"'])
        self.assertEqual(convert.value_lines(["hash", "x", "id"]), ['hash "x" id'])
        self.assertEqual(convert.value_lines(["url", "a b"]), ['url "a b"'])

    def test_numeric_tokens(self):
        self.assertEqual(convert.value_lines(["number", "+1.5", 1.5, "number"]), ['number "+1.5" 1.5 number'])
        self.assertEqual(convert.value_lines(["percentage", "12", 12, "integer"]), ['percentage "12" 12 integer'])
        self.assertEqual(convert.value_lines(["dimension", "0", 0, "integer", "px"]), ['dimension "0" 0 integer "px"'])

    def test_unicode_range(self):
        self.assertEqual(convert.value_lines(["unicode-range", 0, 127]), ["unicode-range 0 127"])

    def test_errors_standing_for_tokens(self):
        self.assertEqual(convert.value_lines(["error", "bad-url"]), ["bad-url"])
        self.assertEqual(convert.value_lines(["error", ")"]), ["token )"])

    def test_errors_only_reported_make_nothing(self):
        self.assertEqual(convert.value_lines(["error", "eof-in-string"]), [])

    def test_unknown_error_is_refused(self):
        with self.assertRaises(ConvertError):
            convert.value_lines(["error", "invalid"])

    def test_unknown_kind_is_refused(self):
        with self.assertRaises(ConvertError):
            convert.value_lines(["qualified rule", [], []])


class Nesting(unittest.TestCase):
    def test_function_contents_are_indented(self):
        item = ["function", "f", ["ident", "a"], ["()", ["number", "1", 1, "integer"]]]
        self.assertEqual(convert.value_lines(item),
                         ['function "f"', '  ident "a"', "  block (", '    number "1" 1 integer'])

    def test_unicode_range_found_inside_blocks(self):
        self.assertTrue(convert.has_unicode_range([["{}", ["function", "f", ["unicode-range", 1, 1]]]]))
        self.assertFalse(convert.has_unicode_range([["ident", "u"], "+"]))


class DraftChanges(unittest.TestCase):
    def test_old_item_replaced_by_new_ones(self):
        expected = [["ident", "a"], ["ident", chr(0x80) + chr(0x81)]]
        self.assertEqual(convert.with_draft_changes("component_value_list", 6, expected),
                         [["ident", "a"], chr(0x80), chr(0x81)])

    def test_other_tests_unchanged(self):
        self.assertEqual(convert.with_draft_changes("component_value_list", 5, [["ident", "a"]]), [["ident", "a"]])

    def test_missing_old_item_is_refused(self):
        with self.assertRaises(ConvertError):
            convert.with_draft_changes("component_value_list", 6, [["ident", "a"]])


class Files(unittest.TestCase):
    def write(self, folder, pairs):
        path = Path(folder) / "component_value_list.json"
        path.write_text(json.dumps(pairs), encoding="utf-8")
        return path

    def test_each_pair_is_a_test(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.write(folder, ["a", [["ident", "a"]], "u+1", [["unicode-range", 1, 1]]])
            self.assertEqual(convert.file_lines(path), [
                'test "component_value_list" 0', 'input "a"', 'expect ident "a"', "end",
                'test "component_value_list" 1', 'input "u+1"', "unicodeRanges", "expect unicode-range 1 1", "end",
            ])

    def test_an_input_without_output_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            path = self.write(folder, ["a"])
            with self.assertRaises(ConvertError):
                convert.file_lines(path)


if __name__ == "__main__":
    unittest.main()
