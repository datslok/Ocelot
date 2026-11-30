"""Tests of tools/generate_entities.py: reading entities.json (names, values, refusals), the sort, the shared name
pool and the C++ it writes. The whole table is checked against html5lib's namedEntities tests by
tests/html5lib_tokenizer_test.cpp and tests/named_character_reference_matcher_test.cpp.

Run from the repo root: python -I tools/test_generate_entities.py
"""

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_entities  # noqa: E402
from generate_entities import GenerateError  # noqa: E402


def entities_json(*entries):
    """entities.json's shape: each name with its code points and the characters they make."""
    return json.dumps({name: {"codepoints": points, "characters": "".join(map(chr, points))}
                       for name, points in entries})


class ReadEntities(unittest.TestCase):
    def test_names_lose_the_ampersand_and_sort_by_bytes(self):
        text = entities_json(("&amp;", [38]), ("&AMP", [38]), ("&amp", [38]), ("&Aacute;", [193]))
        names = [name for name, _ in generate_entities.read_entities(text)]
        self.assertEqual(names, ["AMP", "Aacute;", "amp", "amp;"])

    def test_values_are_utf16_code_units(self):
        text = entities_json(("&Afr;", [0x1D504]), ("&nvlt;", [0x3C, 0x20D2]))
        values = dict(generate_entities.read_entities(text))
        self.assertEqual(values["Afr;"], [0xD835, 0xDD04])
        self.assertEqual(values["nvlt;"], [0x3C, 0x20D2])

    def test_refuses_a_value_past_two_units(self):
        with self.assertRaises(GenerateError):
            generate_entities.read_entities(entities_json(("&x;", [0x1D504, 0x41])))

    def test_refuses_an_unexpected_name(self):
        with self.assertRaises(GenerateError):
            generate_entities.read_entities(entities_json(("amp;", [38])))
        with self.assertRaises(GenerateError):
            generate_entities.read_entities(entities_json(("&a-b;", [38])))

    def test_refuses_characters_that_disagree(self):
        text = json.dumps({"&x;": {"codepoints": [65], "characters": "B"}})
        with self.assertRaises(GenerateError):
            generate_entities.read_entities(text)


class Pool(unittest.TestCase):
    def test_a_name_starting_the_next_shares_its_text(self):
        pool, offsets = generate_entities.pool_offsets(["amp", "amp;", "and;", "not", "not;", "notin;"])
        # "not;" does not start "notin;", so it keeps text of its own.
        self.assertEqual(pool, "amp;and;not;notin;")
        self.assertEqual(offsets, [0, 0, 4, 8, 8, 12])

    def test_every_name_is_at_its_offset(self):
        names = ["a", "ab", "b", "ba", "bb"]
        pool, offsets = generate_entities.pool_offsets(names)
        for name, offset in zip(names, offsets):
            self.assertEqual(pool[offset:offset + len(name)], name)


class Source(unittest.TestCase):
    def test_writes_each_entry_and_the_pool(self):
        references = [("amp", [38]), ("amp;", [38]), ("nvlt;", [0x3C, 0x20D2])]
        pool, offsets = generate_entities.pool_offsets([name for name, _ in references])
        text = generate_entities.source(references, pool, offsets)
        self.assertIn("{.value = {0x0026, 0x0000}, .nameOffset = 0, .nameLength = 3}, // amp", text)
        self.assertIn("{.value = {0x003C, 0x20D2}, .nameOffset = 4, .nameLength = 5}, // nvlt;", text)
        self.assertIn('    "amp;nvlt;";', text)

    def test_header_states_the_count(self):
        self.assertIn("namedCharacterReferenceCount = 3;", generate_entities.header() % 3)


if __name__ == "__main__":
    unittest.main()
