"""Builds a code point trie: one byte for each of the 1114112 code points, stored in blocks of 64 shared between
identical stretches, read back in two memory loads in the BMP (docs/research/UNICODE.md, "Storing it").

Used by tools/generate_unicode.py, which writes the trie as C++. The layout is ICU's UCPTrie "fast" type over the BMP
(an index of 1024 block offsets, 10:6 bits, ASCII read directly). Above the BMP we differ from UCPTrie's four stages
(6:5:5:4): one more stage of chunks, each 64 block offsets covering 4096 code points, so every lookup shares the same
64-value blocks. Coarser than UCPTrie, and simpler; past high_start every code point has one value and no table.
"""

from dataclasses import dataclass

CODE_POINT_LIMIT = 0x110000
BMP_LIMIT = 0x10000
ASCII_LIMIT = 0x80

BLOCK_SHIFT = 6
BLOCK_SIZE = 1 << BLOCK_SHIFT
BLOCK_MASK = BLOCK_SIZE - 1

# A chunk is 64 block offsets: 4096 code points above the BMP.
CHUNK_SHIFT = 12
CHUNK_SIZE = 1 << (CHUNK_SHIFT - BLOCK_SHIFT)
CHUNK_MASK = CHUNK_SIZE - 1

# Offsets are stored in 16 bits.
OFFSET_LIMIT = 1 << 16
VALUE_LIMIT = 1 << 8


class TrieError(Exception):
    pass


@dataclass(frozen=True)
class CodePointTrie:
    # The BMP's 1024 block offsets into data, then each chunk's 64.
    index: list[int]
    # For each 4096 code points from U+10000 to high_start: where its chunk starts in index.
    chunks: list[int]
    data: list[int]
    # A multiple of 4096, at least U+10000: from here every code point has high_value.
    high_start: int
    high_value: int

    def size_in_bytes(self):
        return len(self.data) + 2 * (len(self.index) + len(self.chunks))


def find_high_start(values):
    """The lowest chunk boundary, U+10000 or above, from which every value equals the last code point's."""
    high_value = values[-1]
    high_start = CODE_POINT_LIMIT
    while high_start > BMP_LIMIT:
        chunk_start = high_start - (1 << CHUNK_SHIFT)
        if any(value != high_value for value in values[chunk_start:high_start]):
            break
        high_start = chunk_start
    return high_start


def _overlap(data, block):
    """How many of block's first values equal data's last ones, short of the whole block."""
    for length in range(len(block) - 1, 0, -1):
        if data.endswith(block[:length]):
            return length
    return 0


class _BlockStore:
    """The data array, compacted as ICU's builder does (umutablecptrie.cpp: a hash of every data offset, getOverlap):
    a block already anywhere in the data, not only at a block boundary, is read from there; a new one starts inside
    the end of the data where they match. The lookup reads offset + (c & 63) whatever the offset, so it is unchanged.
    """

    def __init__(self):
        self.data = bytearray()
        # Blocks already placed, so a repeat skips the search.
        self.offsets = {}

    def add(self, block, share=True):
        block = bytes(block)
        if not share:
            return self._append(block, 0)
        if block in self.offsets:
            return self.offsets[block]
        found = self.data.find(block)
        offset = found if found != -1 else self._append(block, _overlap(self.data, block))
        self.offsets[block] = offset
        return offset

    def _append(self, block, overlap):
        offset = len(self.data) - overlap
        # Stops early: once past what 16-bit offsets reach, every later search would only grow slower.
        if offset >= OFFSET_LIMIT:
            raise TrieError(f"data passes {OFFSET_LIMIT} values: block offsets pass 16 bits")
        self.data += block[overlap:]
        return offset


def _check_values(values):
    if len(values) != CODE_POINT_LIMIT:
        raise TrieError(f"expected {CODE_POINT_LIMIT} values, got {len(values)}")
    for code_point, value in enumerate(values):
        if not 0 <= value < VALUE_LIMIT:
            raise TrieError(f"U+{code_point:04X}: value {value} does not fit in a byte")


def _check_offsets(trie):
    # The last block must start where a 16-bit offset reaches, and so must the last chunk.
    if len(trie.data) - BLOCK_SIZE >= OFFSET_LIMIT:
        raise TrieError(f"data is {len(trie.data)} values: block offsets pass 16 bits")
    if len(trie.index) - CHUNK_SIZE >= OFFSET_LIMIT:
        raise TrieError(f"index is {len(trie.index)} entries: chunk offsets pass 16 bits")


def build(values):
    """A trie holding values[code_point] for every code point; values is a list of 1114112 bytes."""
    _check_values(values)
    high_start = find_high_start(values)
    store = _BlockStore()
    block_offsets = []
    for block_start in range(0, high_start, BLOCK_SIZE):
        block = tuple(values[block_start : block_start + BLOCK_SIZE])
        # ASCII is read straight from data[code_point], so its two blocks come first and are never shared.
        share = block_start >= ASCII_LIMIT
        block_offsets.append(store.add(block, share))

    bmp_blocks = BMP_LIMIT >> BLOCK_SHIFT
    index = block_offsets[:bmp_blocks]
    chunks = []
    chunk_offsets = {}
    for chunk_start in range(bmp_blocks, len(block_offsets), CHUNK_SIZE):
        chunk = tuple(block_offsets[chunk_start : chunk_start + CHUNK_SIZE])
        if chunk not in chunk_offsets:
            chunk_offsets[chunk] = len(index)
            index.extend(chunk)
        chunks.append(chunk_offsets[chunk])

    data = list(store.data)
    trie = CodePointTrie(index=index, chunks=chunks, data=data, high_start=high_start, high_value=values[-1])
    _check_offsets(trie)
    return trie


def get(trie, code_point):
    """The value of one code point, read as the C++ reader does (src/unicode/code_point_trie.h); any number past
    U+10FFFF gives high_value."""
    if code_point < ASCII_LIMIT:
        return trie.data[code_point]
    if code_point < BMP_LIMIT:
        return trie.data[trie.index[code_point >> BLOCK_SHIFT] + (code_point & BLOCK_MASK)]
    if code_point < trie.high_start:
        chunk = trie.chunks[(code_point - BMP_LIMIT) >> CHUNK_SHIFT]
        block = trie.index[chunk + ((code_point >> BLOCK_SHIFT) & CHUNK_MASK)]
        return trie.data[block + (code_point & BLOCK_MASK)]
    return trie.high_value
