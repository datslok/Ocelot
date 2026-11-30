"""Tests of tools/convert_tokenizer_tests.py: the quoted strings, double-escaped tests, joined characters, each token
kind's line and a whole test's lines. What the C++ tokenizer makes of them is tests/html5lib_tokenizer_test.cpp's.

Run from the repo root: python -I tools/test_convert_tokenizer_tests.py
"""

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import convert_tokenizer_tests as convert  # noqa: E402
from convert_tokenizer_tests import ConvertError  # noqa: E402


class Quoted(unittest.TestCase):
    def test_printable_ascii_stays(self):
        self.assertEqual(convert.quoted("a b=c"), '"a b=c"')

    def test_quote_backslash_and_controls_are_escaped(self):
        self.assertEqual(convert.quoted('"\\\n\x00'), '"\\u0022\\u005C\\u000A\\u0000"')

    def test_printable_range_ends_before_delete(self):
        self.assertEqual(convert.quoted("~\x7f"), '"~\\u007F"')

    def test_past_ascii_is_utf16_code_units(self):
        self.assertEqual(convert.quoted("é\U0001d56b"), '"\\u00E9\\uD835\\uDD6B"')

    def test_lone_surrogate_stays_one_unit(self):
        self.assertEqual(convert.quoted("\ud800"), '"\\uD800"')

    def test_missing_is_null(self):
        self.assertEqual(convert.quoted(None), "null")


class DoubleEscaped(unittest.TestCase):
    def test_escapes_are_read_again(self):
        self.assertEqual(convert.unescape("a\\uDBC0b", True), "a\udbc0b")

    def test_left_alone_otherwise(self):
        self.assertEqual(convert.unescape("a\\uDBC0b", False), "a\\uDBC0b")


class Tokens(unittest.TestCase):
    def test_adjacent_characters_are_joined(self):
        tokens = [["Character", "a"], ["Character", "b"], ["EndTag", "x"], ["Character", "c"]]
        self.assertEqual(convert.joined_characters(tokens), [["Character", "ab"], ["EndTag", "x"], ["Character", "c"]])

    def test_doctype_writes_force_quirks_from_correctness(self):
        self.assertEqual(convert.token_line(["DOCTYPE", "html", None, "", False], False),
                         'token DOCTYPE "html" null "" 1')
        self.assertEqual(convert.token_line(["DOCTYPE", None, None, None, True], False),
                         "token DOCTYPE null null null 0")

    def test_start_tag_sorts_attributes_and_writes_self_closing(self):
        self.assertEqual(convert.token_line(["StartTag", "a", {"z": "1", "b": ""}], False),
                         'token StartTag "a" 0 "b" "" "z" "1"')
        self.assertEqual(convert.token_line(["StartTag", "br", {}, True], False), 'token StartTag "br" 1')

    def test_other_kinds(self):
        self.assertEqual(convert.token_line(["EndTag", "p"], False), 'token EndTag "p"')
        self.assertEqual(convert.token_line(["Comment", "x"], False), 'token Comment "x"')
        self.assertEqual(convert.token_line(["ProcessingInstruction", "foo", "bar?"], False),
                         'token ProcessingInstruction "foo" "bar?"')

    def test_unknown_kind_is_refused(self):
        with self.assertRaises(ConvertError):
            convert.token_line(["Bogus", "x"], False)


class WholeTests(unittest.TestCase):
    def test_lines_of_one_test(self):
        test = {"description": "d", "input": "<a>", "output": [["StartTag", "a", {}]],
                "initialStates": ["RCDATA state", "Data state"], "lastStartTag": "a",
                "errors": [{"code": "eof-in-tag", "line": 1, "col": 4}]}
        self.assertEqual(convert.test_lines("f.test", 3, test), [
            'test "f.test" 3 "d"', 'input "<a>"', "state rcdata", "state data", 'lastStartTag "a"',
            'token StartTag "a" 0', "error eof-in-tag 1 4", "end"])

    def test_data_state_by_default(self):
        test = {"description": "d", "input": "", "output": []}
        self.assertIn("state data", convert.test_lines("f.test", 0, test))

    def test_unknown_state_is_refused(self):
        test = {"description": "d", "input": "", "output": [], "initialStates": ["Bogus state"]}
        with self.assertRaises(ConvertError):
            convert.test_lines("f.test", 0, test)

    def test_double_escaped_test_unescapes_input_and_output(self):
        test = {"description": "d", "input": "\\uD800", "output": [["Character", "\\uD800"]], "doubleEscaped": True}
        lines = convert.test_lines("f.test", 0, test)
        self.assertIn('input "\\uD800"', lines)
        self.assertIn('token Character "\\uD800"', lines)

    def test_folder_skips_xml_violation(self):
        with tempfile.TemporaryDirectory() as folder:
            one = {"tests": [{"description": "d", "input": "x", "output": [["Character", "x"]]}]}
            Path(folder, "a.test").write_text(json.dumps(one), encoding="utf-8")
            Path(folder, "xmlViolation.test").write_text(json.dumps({"xmlViolationTests": []}), encoding="utf-8")
            lines = convert.convert(folder)
        self.assertEqual(lines[0], 'test "a.test" 0 "d"')
        self.assertEqual(sum(line.startswith("test ") for line in lines), 1)


if __name__ == "__main__":
    unittest.main()
