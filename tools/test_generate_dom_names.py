"""Tests of tools/generate_dom_names.py: reading known_names.txt (comments, duplicates, refusals), the sort, the
enumerators and the C++ it writes. The table itself is checked by tests/local_name_table_test.cpp.

Run from the repo root: python -I tools/test_generate_dom_names.py
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_dom_names  # noqa: E402
from generate_dom_names import GenerateError  # noqa: E402


class ReadNames(unittest.TestCase):
    def test_skips_comments_and_blank_lines(self):
        names = generate_dom_names.read_names("# HTML\ndiv\n\n  span  \n# SVG\n")
        self.assertEqual(names, ["div", "span"])

    def test_a_name_listed_twice_is_kept_once(self):
        self.assertEqual(generate_dom_names.read_names("title\nstyle\ntitle\n"), ["style", "title"])

    def test_sorts_by_code_units(self):
        # Upper-case letters sort before lower-case, as UTF-16 code units compare in C++.
        names = generate_dom_names.read_names("feBlend\nfe\nfeTile\nfeblend\n")
        self.assertEqual(names, ["fe", "feBlend", "feTile", "feblend"])

    def test_refuses_what_is_not_a_local_name(self):
        for bad in ["xlink:href", "-a", "a-", "a b", "1a", "café"]:
            with self.subTest(bad=bad), self.assertRaises(GenerateError):
                generate_dom_names.read_names(bad)


class Identifiers(unittest.TestCase):
    def test_dashes_become_camel_case(self):
        self.assertEqual(generate_dom_names.identifier("accept-charset"), "acceptCharset")
        self.assertEqual(generate_dom_names.identifier("annotation-xml"), "annotationXml")
        self.assertEqual(generate_dom_names.identifier("foreignObject"), "foreignObject")

    def test_keywords_get_an_underscore(self):
        self.assertEqual(generate_dom_names.identifier("template"), "template_")
        self.assertEqual(generate_dom_names.identifier("class"), "class_")
        self.assertEqual(generate_dom_names.identifier("div"), "div")

    def test_refuses_two_names_with_one_enumerator(self):
        with self.assertRaises(GenerateError):
            generate_dom_names.identifiers(["stroke-width", "strokeWidth"])


class Source(unittest.TestCase):
    def test_header_lists_enumerators_in_order_and_the_count(self):
        text = generate_dom_names.header(["a", "accept-charset", "template"])
        self.assertIn("    a,\n    acceptCharset,\n    template_,\n};", text)
        self.assertIn("knownLocalNameCount = 3;", text)

    def test_source_lists_each_name_at_its_position(self):
        text = generate_dom_names.source(["a", "accept-charset"])
        self.assertIn('    u"a",\n    u"accept-charset",\n};', text)


if __name__ == "__main__":
    unittest.main()
