#include "unicode/line_breaker.h"

#include "base/utf16.h"

#include <array>
#include <cstdint>

namespace unicode {

namespace {

constexpr std::size_t noPosition = static_cast<std::size_t>(-1);

} // namespace

LineBreaker::LineBreaker(std::span<const char16_t> text, const BreakMachine& machine) : text(text), machine(machine) {}

// The paper's Get_Breaks (§9.3.2), one turn of its Find_All_Breaks loop a call; its line numbers in the comments.
std::optional<BreakOpportunity> LineBreaker::next() {
    // 11: run while the last break is before the end.
    if (lastBreak >= text.size()) {
        return std::nullopt;
    }
    // 14 to 20.
    std::uint8_t state = machine.start;
    std::size_t lastAccepting = noPosition;
    bool lastMandatory = false;
    std::array<std::size_t, BreakMachine::maxLookaheads> lookaheadPositions;
    lookaheadPositions.fill(noPosition);
    std::size_t position = lastBreak;
    bool endRead = false;
    while (true) {
        // 24 to 29: past the end, the symbol holding "eot". Read once: we differ from the paper, which would read it
        // again for ever if a machine had a transition from the end on to more ends.
        std::uint8_t symbol = machine.endOfText;
        if (position < text.size()) {
            const base::CodePointRead read = base::codePointAt(text, position);
            symbol = machine.symbol(read.codePoint);
            position += read.length;
        } else if (endRead) {
            break;
        } else {
            endRead = true;
        }
        // 30 to 35.
        const std::uint8_t to = machine.next(state, symbol);
        if (to == BreakMachine::noTransition) {
            break;
        }
        state = to;
        // 37 to 45.
        const BreakState& entered = machine.states[state];
        if (entered.accepting == BreakState::Accepting::Yes) {
            lastAccepting = position;
            lastMandatory = entered.mandatory;
        } else if (entered.accepting == BreakState::Accepting::Lookahead &&
                   lookaheadPositions[entered.acceptingLookahead] != noPosition) {
            lastBreak = lookaheadPositions[entered.acceptingLookahead];
            return BreakOpportunity{.position = lastBreak, .mandatory = entered.mandatory};
        }
        // 47 to 49.
        if (entered.lookahead != BreakState::noLookahead) {
            lookaheadPositions[entered.lookahead] = position;
        }
    }
    // 33. The paper leaves the last accepting position unset when none was met; we break after one character.
    if (lastAccepting == noPosition) {
        ++stalls;
        lastBreak += base::codePointAt(text, lastBreak).length;
        return BreakOpportunity{.position = lastBreak, .mandatory = false};
    }
    lastBreak = lastAccepting;
    return BreakOpportunity{.position = lastBreak, .mandatory = lastMandatory};
}

} // namespace unicode
