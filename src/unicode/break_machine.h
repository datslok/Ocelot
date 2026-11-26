#pragma once

#include "unicode/code_point_trie.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace unicode {

// One state of a Unicode break machine (the proposed UAX #14 §9.3.1,
// https://www.unicode.org/L2/L2026/26135-finite-automata.pdf).
struct BreakState {
    // Yes: a break may follow this state. Lookahead: the break goes where acceptingLookahead was last recorded.
    enum class Accepting : std::uint8_t { No, Yes, Lookahead };
    static constexpr std::uint8_t noLookahead = 0xFF;

    Accepting accepting = Accepting::No;
    std::uint8_t acceptingLookahead = noLookahead;
    // The lookahead whose place is recorded on entering this state, or noLookahead.
    std::uint8_t lookahead = noLookahead;
    bool mandatory = false;
};

// A machine as tools/generate_break_machine.py writes it from Unicode's three files: each code point's symbol in a
// trie, then one byte a transition, indexed state * symbols + symbol. Names are kept for tests and debugging.
struct BreakMachine {
    static constexpr std::uint8_t noTransition = 0xFF;
    // Lookahead slots a breaker keeps, without allocating; the generator refuses a machine needing more.
    static constexpr std::size_t maxLookaheads = 4;

    const CodePointTrie& symbols;
    std::span<const std::uint8_t> transitions;
    std::span<const BreakState> states;
    std::span<const std::string_view> symbolNames;
    std::span<const std::string_view> stateNames;
    std::span<const std::string_view> lookaheadNames;
    std::uint8_t start = 0;
    // The symbol holding the string "eot", read past the text's end (§9.3.2).
    std::uint8_t endOfText = 0;

    // Safe for any number a page sends: the trie answers every one with a symbol.
    std::uint8_t symbol(char32_t codePoint) const {
        return symbols.get(codePoint);
    }

    // No checks: state and symbol come from this machine, whose generator checked every cell names a state.
    std::uint8_t next(std::uint8_t state, std::uint8_t symbol) const {
        return transitions[state * symbolNames.size() + symbol];
    }
};

} // namespace unicode
