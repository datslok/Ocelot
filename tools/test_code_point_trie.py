"""Tests of tools/code_point_trie.py, the trie the Unicode tables are stored in.

Run from the repo root: python -I tools/test_code_point_trie.py
"""

import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import code_point_trie  # noqa: E402
from code_point_trie import BMP_LIMIT, CODE_POINT_LIMIT, TrieError  # noqa: E402


def from_ranges(default, ranges):
    """Values for every code point: default, then each (first, last, value) in order."""
    values = [default] * CODE_POINT_LIMIT
    for first, last, value in ranges:
        values[first : last + 1] = [value] * (last - first + 1)
    return values


def random_runs(seed, longest, end):
    """Runs of random values and lengths up to longest, then one value from end on, as real properties end."""
    generator = random.Random(seed)
    values = []
    while len(values) < end:
        values.extend([generator.randrange(256)] * generator.randint(1, longest))
    del values[end:]
    return values + [7] * (CODE_POINT_LIMIT - end)


class TrieTest(unittest.TestCase):
    def assert_every_code_point(self, values):
        trie = code_point_trie.build(values)
        wrong = [c for c in range(CODE_POINT_LIMIT) if code_point_trie.get(trie, c) != values[c]]
        self.assertEqual(wrong[:5], [], f"{len(wrong)} code points read wrong")
        # Past U+10FFFF, as an unchecked number from a page might be: the last value, never outside the tables.
        for number in (CODE_POINT_LIMIT, 0xFFFFFFFF):
            self.assertEqual(code_point_trie.get(trie, number), values[-1])
        return trie


class EveryCodePoint(TrieTest):
    def test_one_value(self):
        trie = self.assert_every_code_point([3] * CODE_POINT_LIMIT)
        self.assertEqual(trie.high_start, BMP_LIMIT)
        self.assertEqual(trie.chunks, [])

    # Ranges starting and ending on each side of the boundaries the lookup changes at: ASCII, a block, the BMP, a
    # chunk, and the last code point.
    def test_boundaries(self):
        ranges = [
            (0x41, 0x5A, 1),
            (0x7F, 0x80, 2),
            (0x3F, 0x40, 3),
            (0xFFC0, 0xFFFF, 4),
            (0xFFFF, 0x10000, 5),
            (0x10FFF, 0x11000, 6),
            (0x1F600, 0x1F64F, 7),
            (0x10FFFF, 0x10FFFF, 8),
        ]
        trie = self.assert_every_code_point(from_ranges(0, ranges))
        self.assertEqual(trie.high_start, CODE_POINT_LIMIT)

    # Short runs share few blocks, so they stay below U+4000, as busy stretches of real properties do; over the whole
    # range they would pass what 16-bit offsets reach (test_too_big).
    def test_short_runs(self):
        self.assert_every_code_point(random_runs(seed=1, longest=100, end=0x4000))

    def test_long_runs(self):
        trie = self.assert_every_code_point(random_runs(seed=2, longest=20000, end=0xE0000))
        self.assertEqual(trie.high_start, 0xE0000)


class Layout(TrieTest):
    # Identical blocks are stored once: two far-apart copies of one pattern add one block, not two.
    def test_blocks_shared(self):
        pattern = list(range(64))
        values = [0] * CODE_POINT_LIMIT
        values[0x1000:0x1040] = pattern
        values[0x5000:0x5040] = pattern
        trie = code_point_trie.build(values)
        # ASCII's two blocks of zeros, then the pattern once; its leading 0 overlaps the zeros before it.
        self.assertEqual(len(trie.data), 128 + 63)

    # As ICU's builder (umutablecptrie.cpp, getOverlap and its hash of every data offset): a new block starts inside
    # the end of the data where they match, and a block already in the data anywhere, not only at a block boundary,
    # is read from there.
    def test_blocks_overlap_and_found_anywhere(self):
        values = [0] * CODE_POINT_LIMIT
        values[0x1000:0x1040] = [0] * 32 + [1] * 32
        values[0x1040:0x1080] = [1] * 32 + [2] * 32
        values[0x2000:0x2040] = [0] * 16 + [1] * 32 + [2] * 16
        trie = self.assert_every_code_point(values)
        # ASCII's 128 zeros, 32 ones overlapping them, 32 twos overlapping the ones; the block at U+2000 is inside.
        self.assertEqual(len(trie.data), 128 + 32 + 32)

    # ASCII is read straight from data, even when its second block equals its first and could have been shared.
    def test_ascii_direct(self):
        trie = code_point_trie.build([5] * CODE_POINT_LIMIT)
        self.assertEqual(trie.data[:128], [5] * 128)

    # Identical chunks above the BMP are stored once in the index.
    def test_chunks_shared(self):
        values = from_ranges(0, [(0x10000, 0x10000, 1), (0x20000, 0x20000, 1)])
        trie = code_point_trie.build(values)
        # Up to U+20FFF: the BMP's 1024 offsets, one chunk with the 1 at its start (twice), one all zeros (15 times).
        self.assertEqual(trie.high_start, 0x21000)
        self.assertEqual(len(trie.chunks), 17)
        self.assertEqual(len(trie.index), 1024 + 2 * 64)


class Refused(unittest.TestCase):
    def test_wrong_length(self):
        with self.assertRaises(TrieError):
            code_point_trie.build([0] * 100)

    def test_value_past_a_byte(self):
        values = [0] * CODE_POINT_LIMIT
        values[0x1234] = 256
        with self.assertRaises(TrieError):
            code_point_trie.build(values)

    # Values that never repeat cannot be shared: the data passes what 16-bit offsets reach.
    def test_too_big(self):
        generator = random.Random(3)
        values = [generator.randrange(256) for _ in range(CODE_POINT_LIMIT)]
        with self.assertRaises(TrieError):
            code_point_trie.build(values)


if __name__ == "__main__":
    unittest.main()
