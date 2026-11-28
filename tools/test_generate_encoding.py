"""Tests of tools/generate_encoding.py: C++ names from the spec's names, reading encodings.json, the checks on its
labels and the order of the labels it writes; the single-byte indexes it reads, refuses and writes. The tables it
writes from the spec's data are checked by tests/get_encoding_test.cpp and tests/single_byte_decoder_test.cpp.

Run from the repo root: python -I tools/test_generate_encoding.py
"""

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_encoding  # noqa: E402
from generate_encoding import GenerateError  # noqa: E402


def encodings_json(*groups):
    """encodings.json's shape: a list of groups, each a heading and its encodings with their labels."""
    return json.dumps([
        {"heading": heading, "encodings": [{"name": name, "labels": labels} for name, labels in encodings]}
        for heading, encodings in groups
    ])


class Identifier(unittest.TestCase):
    def test_spec_names_become_lower_camel_case(self):
        cases = {
            "UTF-8": "utf8",
            "ISO-8859-2": "iso8859_2",
            "ISO-8859-8-I": "iso8859_8I",
            "windows-1252": "windows1252",
            "x-user-defined": "xUserDefined",
            "UTF-16BE": "utf16be",
            "Shift_JIS": "shiftJis",
            "KOI8-R": "koi8R",
            "gb18030": "gb18030",
        }
        for name, expected in cases.items():
            self.assertEqual(generate_encoding.identifier(name), expected, name)

    def test_a_name_without_a_cpp_spelling_is_refused(self):
        with self.assertRaises(GenerateError):
            generate_encoding.identifier("UTF 8")
        with self.assertRaises(GenerateError):
            generate_encoding.identifier("-")


class ReadAndCheck(unittest.TestCase):
    def test_encodings_are_read_in_the_specs_order_across_groups(self):
        text = encodings_json(("The Encoding", [("UTF-8", ["utf-8", "utf8"])]),
                              ("Legacy", [("IBM866", ["866"]), ("KOI8-R", ["koi8-r"])]))
        self.assertEqual(generate_encoding.read_encodings(text),
                         [("UTF-8", ["utf-8", "utf8"]), ("IBM866", ["866"]), ("KOI8-R", ["koi8-r"])])

    def test_a_label_shared_by_two_encodings_is_refused(self):
        with self.assertRaises(GenerateError):
            generate_encoding.check([("A", ["x"]), ("B", ["x"])])

    def test_names_that_make_the_same_cpp_name_are_refused(self):
        with self.assertRaises(GenerateError):
            generate_encoding.check([("UTF-8", ["a"]), ("UTF_8", ["b"])])

    def test_a_label_with_uppercase_or_whitespace_is_refused(self):
        for label in ("UTF-8", "utf 8", ""):
            with self.assertRaises(GenerateError, msg=label):
                generate_encoding.check([("UTF-8", [label])])


class Output(unittest.TestCase):
    ENCODINGS = [("UTF-8", ["utf8", "unicode-1-1-utf-8"]), ("windows-1252", ["latin1", "ascii", "cp1252"])]

    def test_labels_are_written_sorted_by_bytes(self):
        source = generate_encoding.source(self.ENCODINGS)
        written = [line.split('"')[1] for line in source.splitlines() if line.startswith("    Label{")]
        self.assertEqual(written, ["ascii", "cp1252", "latin1", "unicode-1-1-utf-8", "utf8"])
        self.assertIn('Label{.label = "latin1", .encoding = Encoding::windows1252}', source)

    def test_header_counts_and_names_the_values_in_order(self):
        text = generate_encoding.header(self.ENCODINGS)
        self.assertIn("    utf8,\n    windows1252,\n", text)
        self.assertIn("encodingCount = 2;", text)
        self.assertIn("labelCount = 5;", text)
        self.assertIn("longestLabel = 17;", text)


class SingleByte(unittest.TestCase):
    NAMES = ["IBM866", "ISO-8859-8", "ISO-8859-8-I"]

    @staticmethod
    def index(first):
        """128 entries from first up, the second null."""
        entries = [first + offset for offset in range(128)]
        entries[1] = None
        return entries

    def indexes_json(self, **overrides):
        indexes = {"ibm866": self.index(0x400), "iso-8859-8": self.index(0x5D0), "big5": [1, 2, 3]}
        indexes.update(overrides)
        return json.dumps(indexes)

    def test_single_byte_names_are_read_from_their_group(self):
        text = encodings_json(("The Encoding", [("UTF-8", ["utf-8"])]),
                              ("Legacy single-byte encodings", [("IBM866", ["866"]), ("KOI8-R", ["koi8"])]))
        self.assertEqual(generate_encoding.single_byte_names(text), ["IBM866", "KOI8-R"])
        with self.assertRaises(GenerateError):
            generate_encoding.single_byte_names(encodings_json(("The Encoding", [("UTF-8", ["utf-8"])])))

    def test_iso_8859_8_i_reads_iso_8859_8s_index(self):
        indexes = generate_encoding.read_single_byte_indexes(self.indexes_json(), self.NAMES)
        self.assertEqual(indexes["ISO-8859-8-I"], indexes["ISO-8859-8"])
        self.assertEqual(indexes["IBM866"][0], 0x400)
        self.assertIsNone(indexes["IBM866"][1])

    def test_a_missing_short_or_unfit_index_is_refused(self):
        bad = {
            "missing": {"ibm866": None},
            "short": {"ibm866": [0x400] * 127},
            "zero": {"ibm866": [0] + [0x400] * 127},
            "past one unit": {"ibm866": [0x10000] + [0x400] * 127},
            "not a number": {"ibm866": ["a"] + [0x400] * 127},
        }
        for case, override in bad.items():
            text = json.loads(self.indexes_json())
            if override["ibm866"] is None:
                del text["ibm866"]
            else:
                text.update(override)
            with self.assertRaises(GenerateError, msg=case):
                generate_encoding.read_single_byte_indexes(json.dumps(text), self.NAMES)

    def test_tables_are_written_once_and_pointed_to_by_encoding(self):
        indexes = generate_encoding.read_single_byte_indexes(self.indexes_json(), self.NAMES)
        encodings = [("UTF-8", ["utf-8"])] + [(name, [name.lower()]) for name in self.NAMES]
        source = generate_encoding.single_byte_source(encodings, indexes)
        self.assertEqual(source.count("constexpr SingleByteIndex iso8859_8 = {"), 1)
        self.assertEqual(source.count("constexpr SingleByteIndex "), 2)
        self.assertIn("    nullptr,\n    &ibm866,\n    &iso8859_8,\n    &iso8859_8,\n", source)
        self.assertIn("constexpr SingleByteIndex ibm866 = {\n    0x0400, 0x0000, 0x0402,", source)


if __name__ == "__main__":
    unittest.main()
