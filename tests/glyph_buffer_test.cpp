#include "test.h"

#include "text/glyph_buffer.h"

#include <cstdint>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <vector>

// The glyph buffer substitution passes run on: copying and writing, finishing a pass, moving forward and back
// (HarfBuzz's move_to), back further than the input read so far, and the caller's bugs it refuses.

namespace {

text::ShapingGlyph glyphOf(std::uint16_t id) {
    return {.glyph = id, .cluster = id};
}

void fill(text::GlyphBuffer& buffer, std::initializer_list<std::uint16_t> ids) {
    buffer.glyphs().clear();
    for (std::uint16_t id : ids) {
        buffer.glyphs().push_back(glyphOf(id));
    }
    buffer.startPass();
}

std::vector<std::uint16_t> idsOf(std::span<const text::ShapingGlyph> glyphs) {
    std::vector<std::uint16_t> ids;
    for (const text::ShapingGlyph& glyph : glyphs) {
        ids.push_back(glyph.glyph);
    }
    return ids;
}

// The output, then the unread input: the sequence moveTo counts places in.
std::vector<std::uint16_t> sequenceOf(text::GlyphBuffer& buffer) {
    std::vector<std::uint16_t> ids = idsOf(buffer.written());
    const std::span<text::ShapingGlyph> input = buffer.inputGlyphs();
    for (std::size_t index = buffer.at(); index < input.size(); ++index) {
        ids.push_back(input[index].glyph);
    }
    return ids;
}

using Ids = std::vector<std::uint16_t>;

} // namespace

// Copied, replaced by two, skipped, then the rest copied by finishPass: the output becomes the glyphs.
TEST(glyphBufferPass) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3, 4});
    buffer.copyCurrent();
    buffer.write(glyphOf(20));
    buffer.write(glyphOf(21));
    buffer.skipTo(buffer.at() + 1);
    CHECK_EQUAL(buffer.current().glyph, 3);
    CHECK_EQUAL(buffer.writtenCount(), 3u);
    buffer.finishPass();
    CHECK(idsOf(buffer.glyphs()) == (Ids{1, 20, 21, 3, 4}));
    CHECK(buffer.written().empty());
    CHECK_EQUAL(buffer.at(), 0u);
}

// Forward from the output's end writes the input's glyphs as they are; back puts them in front of the position again.
TEST(glyphBufferMoveForwardAndBack) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3, 4, 5});
    CHECK(buffer.moveTo(3));
    CHECK(idsOf(buffer.written()) == (Ids{1, 2, 3}));
    CHECK_EQUAL(buffer.current().glyph, 4);
    CHECK(buffer.moveTo(1));
    CHECK(idsOf(buffer.written()) == (Ids{1}));
    CHECK_EQUAL(buffer.current().glyph, 2);
    CHECK(sequenceOf(buffer) == (Ids{1, 2, 3, 4, 5}));
    CHECK(buffer.moveTo(1));
    CHECK(sequenceOf(buffer) == (Ids{1, 2, 3, 4, 5}));
    CHECK(buffer.moveTo(5));
    CHECK(buffer.atEnd());
    buffer.finishPass();
    CHECK(idsOf(buffer.glyphs()) == (Ids{1, 2, 3, 4, 5}));
}

// Glyphs written in place of one: moving back over them needs more slots than the input read so far, so the input
// shifts forward (shift_forward), the glyphs ahead kept in order.
TEST(glyphBufferMoveBackPastWhatWasRead) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3});
    buffer.write(glyphOf(10));
    buffer.write(glyphOf(11));
    buffer.write(glyphOf(12));
    buffer.skipTo(1);
    CHECK(sequenceOf(buffer) == (Ids{10, 11, 12, 2, 3}));
    CHECK(buffer.moveTo(0));
    CHECK(buffer.written().empty());
    CHECK_EQUAL(buffer.current().glyph, 10);
    CHECK(sequenceOf(buffer) == (Ids{10, 11, 12, 2, 3}));
    CHECK(buffer.moveTo(2));
    CHECK(sequenceOf(buffer) == (Ids{10, 11, 12, 2, 3}));
    CHECK_EQUAL(buffer.current().glyph, 12);
    buffer.finishPass();
    CHECK(idsOf(buffer.glyphs()) == (Ids{10, 11, 12, 2, 3}));
}

// Back exactly as far as the input read: the slots read are reused, nothing shifts.
TEST(glyphBufferMoveBackIntoReadSlots) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3, 4});
    buffer.copyCurrent();
    buffer.write(glyphOf(20));
    buffer.skipTo(2);
    CHECK(buffer.moveTo(0));
    CHECK_EQUAL(buffer.at(), 0u);
    CHECK(sequenceOf(buffer) == (Ids{1, 20, 3, 4}));
    CHECK_EQUAL(buffer.inputGlyphs().size(), 4u);
}

// A glyph's whole record comes back, not only its id.
TEST(glyphBufferMoveBackKeepsRecords) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2});
    buffer.write({.glyph = 7, .cluster = 40, .codePoint = U'x', .ligatureProperties = 0x31});
    buffer.skipTo(1);
    CHECK(buffer.moveTo(0));
    const text::ShapingGlyph& back = buffer.current();
    CHECK_EQUAL(back.glyph, 7);
    CHECK_EQUAL(back.cluster, 40u);
    CHECK(back.codePoint == U'x');
    CHECK_EQUAL(back.ligatureProperties, 0x31);
}

// The caller's bugs: a place past the glyphs, the current glyph at the end, skipping back or past the input.
TEST(glyphBufferRefusesCallersBugs) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2});
    bool refused = false;
    try {
        (void)buffer.moveTo(3);
    } catch (const std::out_of_range&) {
        refused = true;
    }
    CHECK(refused);
    CHECK(buffer.moveTo(2));
    refused = false;
    try {
        (void)buffer.current();
    } catch (const std::out_of_range&) {
        refused = true;
    }
    CHECK(refused);
    refused = false;
    try {
        buffer.skipTo(1);
    } catch (const std::out_of_range&) {
        refused = true;
    }
    CHECK(refused);
    refused = false;
    try {
        buffer.skipTo(3);
    } catch (const std::out_of_range&) {
        refused = true;
    }
    CHECK(refused);
}

// HarfBuzz's delete_glyph: the cluster kept by the next glyph or the last written sharing it; with nothing written, the
// next glyph's whole cluster taking it; behind, the last cluster written taking it only when it is smaller; the
// position passed each time.
TEST(deleteCurrentKeepsItsCluster) {
    text::GlyphBuffer buffer;
    buffer.glyphs() = {{.glyph = 1, .cluster = 0}, {.glyph = 2, .cluster = 1}, {.glyph = 3, .cluster = 1}};
    buffer.startPass();
    buffer.deleteCurrent();
    CHECK_EQUAL(buffer.at(), 1u);
    CHECK_EQUAL(buffer.inputGlyphs()[1].cluster, 0u);
    CHECK_EQUAL(buffer.inputGlyphs()[2].cluster, 0u);
    buffer.glyphs() = {{.glyph = 1, .cluster = 0}, {.glyph = 2, .cluster = 0}, {.glyph = 3, .cluster = 1}};
    buffer.startPass();
    buffer.deleteCurrent();
    CHECK_EQUAL(buffer.inputGlyphs()[2].cluster, 1u);
    buffer.glyphs() = {{.glyph = 1, .cluster = 5}, {.glyph = 2, .cluster = 5}, {.glyph = 3, .cluster = 3}};
    buffer.startPass();
    buffer.copyCurrent();
    buffer.copyCurrent();
    buffer.deleteCurrent();
    CHECK_EQUAL(buffer.written()[0].cluster, 3u);
    CHECK_EQUAL(buffer.written()[1].cluster, 3u);
    buffer.glyphs() = {{.glyph = 1, .cluster = 5}, {.glyph = 2, .cluster = 3}, {.glyph = 3, .cluster = 3}};
    buffer.startPass();
    buffer.copyCurrent();
    buffer.deleteCurrent();
    CHECK_EQUAL(buffer.written()[0].cluster, 5u);
    buffer.glyphs() = {{.glyph = 1, .cluster = 0}, {.glyph = 2, .cluster = 1}, {.glyph = 3, .cluster = 2}};
    buffer.startPass();
    buffer.copyCurrent();
    buffer.deleteCurrent();
    CHECK_EQUAL(buffer.written()[0].cluster, 0u);
    CHECK_EQUAL(buffer.inputGlyphs()[2].cluster, 2u);
    CHECK_EQUAL(buffer.at(), 2u);
}

// The glyphs saved before a pass come back whole, though the pass wrote into the input moving back.
TEST(restoreGlyphsUndoesAPass) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3});
    buffer.saveGlyphs();
    buffer.write(glyphOf(7));
    buffer.write(glyphOf(8));
    buffer.skipTo(1);
    CHECK(buffer.moveTo(0));
    buffer.restoreGlyphs();
    CHECK(idsOf(buffer.glyphs()) == (std::vector<std::uint16_t>{1, 2, 3}));
    CHECK_EQUAL(buffer.at(), 0u);
    CHECK(buffer.written().empty());
}

// Moving charges the work budget a glyph moved, forward or back (move_to); a budget at exactly 0 is still in it.
TEST(moveToChargesEachGlyph) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3, 4, 5});
    buffer.setBudget(5);
    CHECK(buffer.moveTo(3));
    CHECK_EQUAL(buffer.budget(), 2);
    CHECK(buffer.moveTo(1));
    CHECK_EQUAL(buffer.budget(), 0);
    CHECK(buffer.moveTo(1));
    CHECK_EQUAL(buffer.budget(), 0);
}

// Moving back past what was read first shifts the input forward, charged the glyphs from the position to the input's
// end (shift_forward), then the glyphs moved: 2 and 3, then 10, 11 and 12.
TEST(moveToChargesTheShift) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3});
    buffer.write(glyphOf(10));
    buffer.write(glyphOf(11));
    buffer.write(glyphOf(12));
    buffer.skipTo(1);
    buffer.setBudget(5);
    CHECK(buffer.moveTo(0));
    CHECK_EQUAL(buffer.budget(), 0);
    CHECK(sequenceOf(buffer) == (Ids{10, 11, 12, 2, 3}));
}

// Out of budget, a move fails before moving anything, and every move after it fails, even one going nowhere. The
// shift is charged before the glyphs moved, so it alone fails a move back.
TEST(moveToOutOfBudget) {
    text::GlyphBuffer buffer;
    fill(buffer, {1, 2, 3, 4, 5});
    buffer.setBudget(2);
    CHECK(!buffer.moveTo(3));
    CHECK_EQUAL(buffer.budget(), -1);
    CHECK(buffer.written().empty());
    CHECK_EQUAL(buffer.at(), 0u);
    CHECK(!buffer.moveTo(0));
    CHECK_EQUAL(buffer.budget(), -1);

    fill(buffer, {1, 2, 3});
    buffer.write(glyphOf(10));
    buffer.write(glyphOf(11));
    buffer.write(glyphOf(12));
    buffer.skipTo(1);
    buffer.setBudget(1);
    CHECK(!buffer.moveTo(0));
    CHECK_EQUAL(buffer.budget(), -1);
    CHECK(sequenceOf(buffer) == (Ids{10, 11, 12, 2, 3}));
}
