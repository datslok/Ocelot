#include "text/context_apply.h"

#include "text/context_match.h"
#include "text/glyph_matcher.h"
#include "text/substitution.h"

#include <algorithm>
#include <cstddef>
#include <optional>

namespace text {

namespace {

// The lookup a record names applied once at the current glyph (hb_ot_apply_context_t::recurse, then
// SubstLookup::dispatch_recurse_func): under its own flag, which applyAt takes from it; past the nesting limit
// shaping stops, as it does out of budget, each nested lookup costing 1 once the limit is checked. A lookup the font
// lacks, or that was not read, does nothing, though charged.
bool applyNested(std::uint16_t lookupIndex, GlyphBuffer& buffer, ApplyContext& context) {
    if (context.nestingLeft == 0 || !buffer.charge(1)) {
        context.stopped = true;
        return false;
    }
    const SubstitutionLookup* lookup = context.nested ? context.nested->lookup(lookupIndex) : nullptr;
    if (!lookup) {
        return false;
    }
    --context.nestingLeft;
    const bool applied = applyAt(*lookup, buffer, context);
    ++context.nestingLeft;
    return applied;
}

// Where a matched input's glyphs stand, counted over the sequence moveTo counts over, and how many there are now.
struct Positions {
    MatchPositions at{};
    std::ptrdiff_t count = 0;
};

/*
 * The match's positions after a nested lookup at position `index` changed the sequence's length by delta, and the
 * place the pass moves to after the records (apply_lookup's adjustment, step by step as HarfBuzz's). Grown by n,
 * the n glyphs are taken to follow the current one; shrunk by n, the n positions after it to be gone, which HarfBuzz
 * notes is wrong for a deletion and for a nested flag skipping other glyphs (discussion 3538): kept, since the tests
 * compare with HarfBuzz. The end never moves before the current position (chromium 659496). False when the match
 * would pass maxContextLength, which drops the records left.
 */
bool shiftPositions(Positions& positions, std::ptrdiff_t index, std::ptrdiff_t delta, std::ptrdiff_t& end) {
    auto& at = positions.at;
    const std::ptrdiff_t current = static_cast<std::ptrdiff_t>(at[index]);
    end += delta;
    if (end < current) {
        delta += current - end;
        end = current;
    }
    std::ptrdiff_t next = index + 1;
    if (delta > 0) {
        if (delta + positions.count > static_cast<std::ptrdiff_t>(maxContextLength)) {
            return false;
        }
    } else {
        delta = std::max(delta, next - positions.count);
        next -= delta;
    }
    // Shift: positions from next on move by delta places.
    const auto from = at.begin() + next;
    const auto last = at.begin() + positions.count;
    if (delta > 0) {
        std::copy_backward(from, last, last + delta);
    } else {
        std::copy(from, last, from + delta);
    }
    next += delta;
    positions.count += delta;
    // Fill in the new positions, one after another, then move the rest on.
    for (std::ptrdiff_t position = index + 1; position < next; ++position) {
        at[position] = at[position - 1] + 1;
    }
    for (; next < positions.count; ++next) {
        at[next] = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(at[next]) + delta);
    }
    return true;
}

/*
 * The matched rule's records in their order (apply_lookup): each moves the pass to its glyph of the input, as the
 * records before it left the sequence, and applies its lookup there; a record past the input does nothing but cost 1,
 * as a rule may carry 65535 of them. A budget at 0 once moved ends the records without stopping. Then the pass moves
 * past the input, unless it stopped. Positions count over what is written and what is unread, so moving back is
 * moving glyphs from the output back into the input.
 */
void applyRecords(const ContextMatch& match, GlyphBuffer& buffer, ApplyContext& context) {
    const std::size_t written = buffer.writtenCount();
    const std::size_t at = buffer.at();
    Positions positions{.count = match.rule.inputCount()};
    for (std::ptrdiff_t index = 0; index < positions.count; ++index) {
        positions.at[index] = match.input.positions[index] - at + written;
    }
    std::ptrdiff_t end = static_cast<std::ptrdiff_t>(written + match.inputEnd - at);
    for (std::uint16_t number = 0; number < match.rule.recordCount() && !context.stopped; ++number) {
        const SequenceLookupRecord record = match.rule.record(number);
        const std::ptrdiff_t index = record.sequenceIndex;
        const std::size_t length = buffer.sequenceLength();
        // Earlier records may have deleted glyphs this position still counts.
        if (index >= positions.count || positions.at[index] >= length) {
            context.stopped = !buffer.charge(1);
            continue;
        }
        if (!buffer.moveTo(positions.at[index])) {
            context.stopped = true;
            break;
        }
        if (buffer.budget() <= 0) {
            break;
        }
        if (!applyNested(record.lookupIndex, buffer, context)) {
            continue;
        }
        const std::ptrdiff_t delta =
            static_cast<std::ptrdiff_t>(buffer.sequenceLength()) - static_cast<std::ptrdiff_t>(length);
        if (delta != 0 && !shiftPositions(positions, index, delta, end)) {
            break;
        }
    }
    if (context.stopped) {
        return;
    }
    // HarfBuzz asserts the end lies in the sequence; a font is untrusted (rule 9), so it is held there.
    const auto sequence = static_cast<std::ptrdiff_t>(buffer.sequenceLength());
    if (!buffer.moveTo(static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(end, 0, sequence)))) {
        context.stopped = true;
    }
}

} // namespace

bool applyContextual(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context) {
    const std::optional<ContextMatch> match = matchContext(lookup, buffer, context.definitions);
    if (!match) {
        return false;
    }
    applyRecords(*match, buffer, context);
    return true;
}

} // namespace text
