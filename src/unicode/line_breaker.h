#pragma once

#include "unicode/line_break_machine.h"

#include <cstddef>
#include <optional>
#include <span>

namespace unicode {

// A place a line may end: before the code unit at position, after the text when position is its size.
struct BreakOpportunity {
    std::size_t position = 0;
    bool mandatory = false;
};

// UAX #14's line breaks, found one at a time by Unicode's state machine, as the proposed UAX #14 §9.3.2 runs it
// (https://www.unicode.org/L2/L2026/26135-finite-automata.pdf). Text is UTF-16, as the DOM's; positions are its code
// units, never inside a surrogate pair. The cost grows with the text broken so far, not the whole text.
class LineBreaker {
public:
    explicit LineBreaker(std::span<const char16_t> text, const BreakMachine& machine = lineBreakMachine);

    // The next break after the last one, or nothing once the end has been given. None is given before the first
    // code unit (LB2), and an empty text has none.
    std::optional<BreakOpportunity> next();

    // How many breaks came from the machine failing before any break was allowed: then the break falls after one
    // character (the user's pick), so no text can stall the breaker. Unicode's machine never does on its test.
    int stallCount() const {
        return stalls;
    }

private:
    // The code point at position and how many code units it takes. A lone surrogate is read as itself.
    char32_t codePointAt(std::size_t position, std::size_t& length) const;

    std::span<const char16_t> text;
    const BreakMachine& machine;
    std::size_t lastBreak = 0;
    int stalls = 0;
};

} // namespace unicode
