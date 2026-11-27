#include "test.h"
#include "unicode_checks.h"

#include "unicode/line_break_machine.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The line breaking machine tools/generate_break_machine.py wrote from Unicode's PRI #555 files: its states and
// transitions checked against a second reading of those files here, the symbols of characters whose classes UAX #14
// names, and the symbols no character may reach.

namespace {

using unicode::BreakMachine;
using unicode::BreakState;

const BreakMachine& machine = unicode::lineBreakMachine;
constexpr std::string_view machineFolder = "build/third_party/break_machines/";
constexpr std::string_view alphabetic = "AImEastAsian|ALmEastAsianmDottedCircle|SG|XXmExtPictUnassigned";

// Unicode serves these files with CRLF line ends: the CR goes with the spaces.
std::string_view trimmed(std::string_view text) {
    constexpr std::string_view blanks = " \r";
    const auto first = text.find_first_not_of(blanks);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

// A data line's fields between semicolons, trimmed, viewing text; comment and blank lines give none.
std::vector<std::vector<std::string_view>> dataLines(std::string_view text) {
    std::vector<std::vector<std::string_view>> lines;
    while (!text.empty()) {
        const auto end = std::min(text.find('\n'), text.size());
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (trimmed(line).empty() || line.starts_with('#')) {
            continue;
        }
        std::vector<std::string_view> fields;
        for (std::string_view rest = line;;) {
            const auto semicolon = rest.find(';');
            fields.push_back(trimmed(rest.substr(0, semicolon)));
            if (semicolon == std::string_view::npos) {
                break;
            }
            rest.remove_prefix(semicolon + 1);
        }
        lines.push_back(std::move(fields));
    }
    return lines;
}

std::string machineFile(std::string_view part) {
    const std::string name = "LineBreak" + std::string(part);
    return test::readSourceFile(std::string(machineFolder) + name + "/" + name + ".txt");
}

int indexOf(std::span<const std::string_view> names, std::string_view name) {
    const auto found = std::ranges::find(names, name);
    return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

std::string_view symbolName(char32_t codePoint) {
    return machine.symbolNames[machine.symbol(codePoint)];
}

} // namespace

TEST(lineBreakMachineSizes) {
    CHECK_EQUAL(machine.symbolNames.size(), std::size_t{72});
    CHECK_EQUAL(machine.stateNames.size(), std::size_t{144});
    CHECK_EQUAL(machine.lookaheadNames.size(), std::size_t{1});
    CHECK_EQUAL(machine.transitions.size(), machine.stateNames.size() * machine.symbolNames.size());
    CHECK_EQUAL(machine.stateNames[machine.start], std::string_view("START"));
    CHECK_EQUAL(machine.symbolNames[machine.endOfText], std::string_view("BK|NL|eot"));
    CHECK_EQUAL(test::trieLayoutProblem(machine.symbols), std::string());
}

// Every line of LineBreakStates.txt: its Accepting value, its lookahead and whether its break is mandatory.
TEST(lineBreakMachineStatesAsTheFile) {
    const std::string text = machineFile("States");
    const auto lines = dataLines(text);
    CHECK_EQUAL(lines.size(), machine.states.size());
    for (std::size_t number = 0; number < lines.size(); ++number) {
        const auto& fields = lines[number];
        const BreakState& state = machine.states[number];
        CHECK_EQUAL(machine.stateNames[number], fields[0]);
        if (fields[1] == "Yes" || fields[1] == "No") {
            CHECK(state.accepting == (fields[1] == "Yes" ? BreakState::Accepting::Yes : BreakState::Accepting::No));
            CHECK_EQUAL(state.acceptingLookahead, BreakState::noLookahead);
        } else {
            CHECK(state.accepting == BreakState::Accepting::Lookahead);
            CHECK_EQUAL(int{state.acceptingLookahead}, indexOf(machine.lookaheadNames, fields[1]));
        }
        const int lookahead = fields[2].empty() ? BreakState::noLookahead : indexOf(machine.lookaheadNames, fields[2]);
        CHECK_EQUAL(int{state.lookahead}, lookahead);
        CHECK_EQUAL(state.mandatory, fields[3] == "Mandatory");
    }
}

// Every line of LineBreakTransitions.txt is a cell of the table, and every other cell is empty.
TEST(lineBreakMachineTransitionsAsTheFile) {
    const std::string text = machineFile("Transitions");
    const auto lines = dataLines(text);
    for (const auto& fields : lines) {
        const int from = indexOf(machine.stateNames, fields[0]);
        const int symbol = indexOf(machine.symbolNames, fields[1]);
        const int to = indexOf(machine.stateNames, fields[2]);
        CHECK(from >= 0 && symbol >= 0 && to >= 0);
        CHECK_EQUAL(int{machine.next(static_cast<std::uint8_t>(from), static_cast<std::uint8_t>(symbol))}, to);
    }
    const auto filled =
        std::ranges::count_if(machine.transitions, [](std::uint8_t to) { return to != BreakMachine::noTransition; });
    CHECK_EQUAL(static_cast<std::size_t>(filled), lines.size());
}

// UAX #14's classes (https://www.unicode.org/reports/tr14/#Table1), split by East_Asian_Width, General_Category and
// Extended_Pictographic where the rules tell them apart. The user's pick: Thai, with no dictionary yet, goes to SA's
// non-dictionary symbols, AL for letters and CM for marks (LB1).
TEST(lineBreakMachineSymbolsOfKnownCharacters) {
    CHECK_EQUAL(symbolName(U'A'), alphabetic);
    CHECK_EQUAL(symbolName(U'\u25CC'), std::string_view("AL_DottedCircle"));
    CHECK_EQUAL(symbolName(U'\u4E00'), std::string_view("ID_EastAsian"));
    CHECK_EQUAL(symbolName(U' '), std::string_view("SP"));
    CHECK_EQUAL(symbolName(U'\n'), std::string_view("LF"));
    CHECK_EQUAL(symbolName(U'\u2028'), std::string_view("BK|NL|eot"));
    CHECK_EQUAL(symbolName(U'\u0085'), std::string_view("BK|NL|eot"));
    CHECK_EQUAL(symbolName(U'\u00AB'), std::string_view("QU_Pi"));
    CHECK_EQUAL(symbolName(U'\u00BB'), std::string_view("QU_Pf"));
    CHECK_EQUAL(symbolName(U'"'), std::string_view("QUmPimPf"));
    CHECK_EQUAL(symbolName(U'\u0E01'), alphabetic);
    CHECK_EQUAL(symbolName(U'\u0E31'), std::string_view("CM"));
    CHECK_EQUAL(symbolName(U'\u30A1'), std::string_view("NS_EastAsian|CJ"));
    CHECK_EQUAL(symbolName(U'\U0001F466'), std::string_view("EB_EastAsian"));
    CHECK_EQUAL(symbolName(U'\U0001F3FB'), std::string_view("EM"));
    CHECK_EQUAL(symbolName(0x1F02C), std::string_view("ID_ExtPictUnassigned"));
    CHECK_EQUAL(symbolName(0x10FFFF), alphabetic);
    CHECK_EQUAL(symbolName(0x110000), alphabetic);
}

// No character reaches the shadow symbols, which exist only for CSS's tailorings, nor the dictionary symbols, whose
// characters went to their equivalents: exactly these twelve are never met.
TEST(lineBreakMachineSymbolsNoCharacterReaches) {
    std::set<std::uint8_t> reached;
    for (char32_t codePoint = 0; codePoint < test::codePointLimit; ++codePoint) {
        reached.insert(machine.symbol(codePoint));
    }
    std::vector<std::string_view> unreached;
    for (std::size_t symbol = 0; symbol < machine.symbolNames.size(); ++symbol) {
        if (!reached.contains(static_cast<std::uint8_t>(symbol))) {
            unreached.push_back(machine.symbolNames[symbol]);
        }
    }
    const std::vector<std::string_view> expected{"EAST_ASIAN_UNCLASSIFIED",
                                                 "NON_EAST_ASIAN_LOOSE_IN",
                                                 "EAST_ASIAN_LOOSE_IN",
                                                 "NON_EAST_ASIAN_UNCLASSIFIED",
                                                 "NON_EAST_ASIAN_POX",
                                                 "EAST_ASIAN_POX",
                                                 "NON_EAST_ASIAN_PRX",
                                                 "EAST_ASIAN_PRX",
                                                 "LOOSE_HYPHEN",
                                                 "LOOSE_DASH",
                                                 "SAmMnmMc",
                                                 "SA_Mn|SA_Mc"};
    CHECK(unreached == expected);
}

// A few steps the rules name: CR × LF then a mandatory break (LB5), and nothing after a mandatory break (LB4).
TEST(lineBreakMachineSteps) {
    const auto stateNamed = [](std::string_view name) {
        return static_cast<std::uint8_t>(indexOf(machine.stateNames, name));
    };
    const std::uint8_t carriageReturn = machine.next(machine.start, machine.symbol(U'\r'));
    CHECK_EQUAL(machine.stateNames[carriageReturn], std::string_view("CR"));
    const std::uint8_t afterLineFeed = machine.next(carriageReturn, machine.symbol(U'\n'));
    CHECK_EQUAL(machine.stateNames[afterLineFeed], std::string_view("BK"));
    CHECK(machine.states[afterLineFeed].mandatory);
    CHECK_EQUAL(machine.next(afterLineFeed, machine.symbol(U'A')), BreakMachine::noTransition);
    CHECK_EQUAL(int{machine.states[stateNamed("SP IS")].lookahead}, 0);
    CHECK(machine.states[stateNamed("ZW CM")].accepting == BreakState::Accepting::Lookahead);
    CHECK_EQUAL(machine.lookaheadNames[0], std::string_view("ZW / CM"));
}
