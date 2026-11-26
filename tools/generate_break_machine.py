"""Generates one of Unicode's break state machines as C++: reads its three files (PRI #555, the proposed UAX #14 §9.3,
https://www.unicode.org/L2/L2026/26135-finite-automata.pdf), evaluates each symbol's UnicodeSet expression over the
UCD, and writes <name>.h and <name>.cpp, read by src/unicode/break_machine.h (docs/architecture/unicode.md).

CMake runs it at build time:
    python -I tools/generate_break_machine.py <UCD folder> <machine folder> <Prefix> <name> <output folder>
The machine folder holds <Prefix>Symbols/<Prefix>Symbols.txt and likewise States and Transitions, as
tools/fetch_break_machines.py unpacks them. line_break_machine gives unicode::lineBreakMachine.
"""

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import code_point_trie  # noqa: E402
import generate_unicode  # noqa: E402

CODE_POINT_COUNT = code_point_trie.CODE_POINT_LIMIT
EVERY_CODE_POINT = (1 << CODE_POINT_COUNT) - 1
END_OF_TEXT = "eot"
START = "START"
MANDATORY = "Mandatory"
# Bytes in the tables: one value is kept for "none", so at most 255 states, symbols and lookaheads.
NO_TRANSITION = 0xFF
NO_LOOKAHEAD = 0xFF
# Lookahead slots a breaker keeps: BreakMachine::maxLookaheads, which the generated source asserts is this.
MAX_LOOKAHEADS = 4
# The Accepting values, as src/unicode/break_machine.h numbers them.
NO, YES, LOOKAHEAD = 0, 1, 2
ACCEPTING_NAMES = {NO: "No", YES: "Yes", LOOKAHEAD: "Lookahead"}

# The properties the machines' symbols name, and the UCD file each comes from (None: an enumerated file; a name: that
# binary property of a file listing several).
PROPERTY_FILES = {
    "Line_Break": ("LineBreak.txt", None),
    "East_Asian_Width": ("EastAsianWidth.txt", None),
    "General_Category": ("extracted/DerivedGeneralCategory.txt", None),
    "Extended_Pictographic": ("emoji/emoji-data.txt", "Extended_Pictographic"),
}


class MachineError(Exception):
    pass


def loose(name):
    """UAX #44 LM3 (https://www.unicode.org/reports/tr44/#UAX44-LM3): case, spaces, underscores and hyphens ignored.
    The rule's exception for a leading "is" is left out: no machine file uses it."""
    return re.sub(r"[ _-]", "", name).lower()


def data_fields(text, source):
    """Each line's fields, split at semicolons and stripped, with its place; comment and blank lines skipped."""
    for number, line in enumerate(text.splitlines(), start=1):
        if line.strip() and not line.startswith("#"):
            yield f"{source}:{number}", [field.strip() for field in line.split(";")]


# --- UCD properties ---


@dataclass
class Property:
    """One property as a value number a code point, and its values' aliases as loose names to value names."""

    codes: bytes
    value_numbers: dict
    aliases: dict

    def code_points(self, value, where):
        """The code points having value, as bits of an int (bit c for U+c)."""
        names = self.aliases.get(loose(value))
        if names is None:
            raise MachineError(f"{where}: no value {value!r}")
        found = 0
        for name in names:
            number = self.value_numbers.get(name)
            if number is not None:
                found |= bits_where(self.codes, number)
        return found


def bits_where(codes, number):
    """The code points whose value is number, as an int's bits. translate and int(text, 2) run in C: fast over 1.1M."""
    table = bytes(ord("1") if value == number else ord("0") for value in range(256))
    return int(codes.translate(table)[::-1], 2)


def read_value_aliases(text, source):
    """PropertyValueAliases.txt as {loose property alias: {loose value alias: [value names]}}. A value's names are
    every alias on its line, so whichever the data file spells it as is found; a group such as gc=L lists its
    members in a comment ("# Ll | Lm | Lo | Lt | Lu") and stands for them all."""
    aliases = {}
    for number, line in enumerate(text.splitlines(), start=1):
        content, _, comment = line.partition("#")
        fields = [field.strip() for field in content.split(";")]
        if len(fields) < 3:
            continue
        names = fields[1:]
        members = [member.strip() for member in comment.split("|")] if "|" in comment else names
        values = aliases.setdefault(loose(fields[0]), {})
        for name in names:
            values[loose(name)] = members
    return aliases


def make_properties(property_aliases_text, source, value_aliases, ranges_by_property):
    """{loose property alias: Property} for each property whose ranges are given, keyed by its short name."""
    properties = {}
    for where, fields in data_fields(property_aliases_text, source):
        short = fields[0]
        if short not in ranges_by_property:
            continue
        ranges = ranges_by_property[short]
        names = generate_unicode.value_names(ranges)
        codes = bytes(generate_unicode.values_of(ranges, names))
        values = value_aliases.get(loose(short))
        if values is None:
            raise MachineError(f"{where}: no value aliases for {short}")
        found = Property(codes, {name: number for number, name in enumerate(names)}, values)
        for alias in fields:
            properties[loose(alias)] = found
    return properties


def read_properties(ucd_folder):
    property_aliases = (ucd_folder / "PropertyAliases.txt").read_text(encoding="utf-8")
    long_to_short = {fields[1]: fields[0] for _, fields in data_fields(property_aliases, "PropertyAliases.txt")}
    ranges = {}
    for long_name, (file_name, binary_property) in PROPERTY_FILES.items():
        text = (ucd_folder / file_name).read_text(encoding="utf-8")
        if binary_property is None:
            found = generate_unicode.enumerated_ranges(text, file_name)
        else:
            found = generate_unicode.binary_ranges(text, file_name, binary_property)
        ranges[long_to_short[long_name]] = found
    value_text = (ucd_folder / "PropertyValueAliases.txt").read_text(encoding="utf-8")
    value_aliases = read_value_aliases(value_text, "PropertyValueAliases.txt")
    return make_properties(property_aliases, "PropertyAliases.txt", value_aliases, ranges)


# --- UnicodeSet expressions ---


@dataclass
class CharacterSet:
    """Code points as an int's bits, and the strings a set holds ({eot}, a shadow symbol's name)."""

    code_points: int
    strings: frozenset


def combine(left, operator, right):
    if operator == "-":
        return CharacterSet(left.code_points & ~right.code_points, left.strings - right.strings)
    if operator == "&":
        return CharacterSet(left.code_points & right.code_points, left.strings & right.strings)
    return CharacterSet(left.code_points | right.code_points, left.strings | right.strings)


class SetParser:
    """The part of UnicodeSet notation (UTS #35, https://www.unicode.org/reports/tr35/#Unicode_Sets) the machine files
    use: nested [ ], \\p{Property=Value}, literal characters, {strings}, union by juxtaposition, and - and & applied
    left to right. Anything else is refused rather than guessed at: ranges, other escapes, and union mixed with an
    operator at one level, which ICU refuses too."""

    def __init__(self, expression, properties, where):
        self.text = expression
        self.position = 0
        self.properties = properties
        self.where = where

    def fail(self, message):
        raise MachineError(f"{self.where}: {message} at {self.position} in {self.text!r}")

    def skip_spaces(self):
        while self.position < len(self.text) and self.text[self.position].isspace():
            self.position += 1

    def peek(self):
        self.skip_spaces()
        return self.text[self.position] if self.position < len(self.text) else ""

    def parse(self):
        found = self.bracketed()
        if self.peek():
            self.fail("text after the set")
        return found

    def bracketed(self):
        if self.peek() != "[":
            self.fail("expected [")
        self.position += 1
        found = None
        operators = set()
        while True:
            next_character = self.peek()
            if next_character == "]":
                break
            if not next_character:
                self.fail("unclosed [")
            operator = ""
            if found is not None and next_character in "-&":
                operator = next_character
                self.position += 1
            operand_starts_literal = self.peek() not in ("[", "\\", "{", "]", "")
            if operator and operand_starts_literal:
                self.fail("a range or an operator before a character")
            if operator and self.peek() == "]":
                self.fail(f"{operator} without a right operand")
            operand = self.operand()
            if found is None:
                found = operand
                continue
            operators.add(operator)
            if len(operators) > 1:
                self.fail("union mixed with - or & at one level")
            found = combine(found, operator, operand)
        self.position += 1
        return found if found is not None else CharacterSet(0, frozenset())

    def operand(self):
        next_character = self.peek()
        if next_character == "[":
            return self.bracketed()
        if next_character == "\\":
            return self.property()
        if next_character == "{":
            return self.string()
        self.position += 1
        return CharacterSet(1 << ord(next_character), frozenset())

    def property(self):
        match = re.compile(r"\\p\{([^}=]+)=([^}]+)\}").match(self.text, self.position)
        if not match:
            self.fail("expected \\p{Property=Value}")
        self.position = match.end()
        found = self.properties.get(loose(match[1]))
        if found is None:
            self.fail(f"no property {match[1]!r}")
        return CharacterSet(found.code_points(match[2].strip(), self.where), frozenset())

    def string(self):
        end = self.text.find("}", self.position)
        if end == -1:
            self.fail("unclosed {")
        found = self.text[self.position + 1 : end]
        self.position = end + 1
        return CharacterSet(0, frozenset([found]))


def evaluate(expression, properties, where):
    return SetParser(expression, properties, where).parse()


# --- Symbols ---


@dataclass
class Symbol:
    name: str
    characters: CharacterSet
    # The non-dictionary equivalent symbol's name (UAX #14 §9.3.4 as proposed), or None.
    equivalent: str | None


def read_symbols(text, source, properties):
    symbols = []
    for where, fields in data_fields(text, source):
        if len(fields) != 3:
            raise MachineError(f"{where}: expected 'name ; set ; equivalent symbol or nothing'")
        name, expression, equivalent = fields
        if any(symbol.name == name for symbol in symbols):
            raise MachineError(f"{where}: symbol {name!r} named twice")
        symbols.append(Symbol(name, evaluate(expression, properties, where), equivalent or None))
    return symbols


def first_bit(number):
    return (number & -number).bit_length() - 1


def check_partition(symbols, source):
    """§9.3.1: "each code point is in exactly one symbol". Strings, too, may be in one symbol only."""
    covered = 0
    strings = set()
    for symbol in symbols:
        overlap = covered & symbol.characters.code_points
        if overlap:
            raise MachineError(f"{source}: U+{first_bit(overlap):04X} is in {symbol.name} and an earlier symbol")
        covered |= symbol.characters.code_points
        if strings & symbol.characters.strings:
            raise MachineError(f"{source}: {sorted(strings & symbol.characters.strings)} in two symbols")
        strings |= symbol.characters.strings
    if covered != EVERY_CODE_POINT:
        raise MachineError(f"{source}: U+{first_bit(EVERY_CODE_POINT & ~covered):04X} is in no symbol")


def symbol_values(symbols, source):
    """Each code point's symbol number, and the end of text's (the symbol containing the string "eot", §9.3.2). The
    user's pick: a dictionary symbol's characters go to its non-dictionary equivalent symbol, as §9.3.4 allows an
    implementation without dictionary breaking; the dictionary symbols are then never met."""
    check_partition(symbols, source)
    numbers = {symbol.name: number for number, symbol in enumerate(symbols)}
    if len(symbols) > NO_TRANSITION:
        raise MachineError(f"{source}: {len(symbols)} symbols, more than a byte holds")
    values = bytearray(CODE_POINT_COUNT)
    end_of_text = None
    for number, symbol in enumerate(symbols):
        if symbol.equivalent is not None and symbol.equivalent not in numbers:
            raise MachineError(f"{source}: {symbol.name}'s equivalent {symbol.equivalent!r} is not a symbol")
        target = numbers[symbol.equivalent] if symbol.equivalent is not None else number
        set_bits(values, symbol.characters.code_points, target)
        if END_OF_TEXT in symbol.characters.strings:
            end_of_text = number
    if end_of_text is None:
        raise MachineError(f"{source}: no symbol holds the string {END_OF_TEXT!r}")
    return values, end_of_text


def set_bits(values, code_points, number):
    """values[c] = number for each bit c set, a run at a time."""
    reversed_bits = format(code_points, "b")[::-1]
    for run in re.finditer("1+", reversed_bits):
        values[run.start() : run.end()] = bytes([number]) * (run.end() - run.start())


# --- States and transitions ---


@dataclass
class State:
    name: str
    accepting: int
    # The lookahead whose recorded place is the break, when accepting is LOOKAHEAD.
    accepting_lookahead: int
    # The lookahead whose place is recorded on entering this state, or NO_LOOKAHEAD.
    lookahead: int
    mandatory: bool


def read_states(text, source):
    """§9.3.1: name ; Accepting (Yes, No or a lookahead's name) ; a lookahead's name or nothing ; Break_Type. Line
    breaking's only Break_Type is Mandatory; the other machines' (Letter, Number...) are refused until needed."""
    rows = list(data_fields(text, source))
    lookaheads = []
    for where, fields in rows:
        if len(fields) != 4:
            raise MachineError(f"{where}: expected 'name ; accepting ; lookahead ; break type'")
        for name in (fields[1], fields[2]):
            if name not in ("Yes", "No", "") and name not in lookaheads:
                lookaheads.append(name)
    states = []
    for where, (name, accepting, lookahead, break_type) in rows:
        if any(state.name == name for state in states):
            raise MachineError(f"{where}: state {name!r} named twice")
        if break_type not in ("", MANDATORY):
            raise MachineError(f"{where}: break type {break_type!r} is not line breaking's")
        states.append(
            State(
                name=name,
                accepting={"No": NO, "Yes": YES}.get(accepting, LOOKAHEAD),
                accepting_lookahead=lookaheads.index(accepting) if accepting in lookaheads else NO_LOOKAHEAD,
                lookahead=lookaheads.index(lookahead) if lookahead else NO_LOOKAHEAD,
                mandatory=break_type == MANDATORY,
            )
        )
    check_states(states, lookaheads, source)
    return states, lookaheads


def check_states(states, lookaheads, source):
    if not any(state.name == START for state in states):
        raise MachineError(f"{source}: no {START} state")
    if len(states) > NO_TRANSITION:
        raise MachineError(f"{source}: more states than a byte holds")
    if len(lookaheads) > MAX_LOOKAHEADS:
        raise MachineError(f"{source}: {len(lookaheads)} lookaheads, more than a breaker keeps")
    for number, name in enumerate(lookaheads):
        if not any(state.lookahead == number for state in states):
            raise MachineError(f"{source}: lookahead {name!r} is never recorded")
        if not any(state.accepting_lookahead == number for state in states):
            raise MachineError(f"{source}: lookahead {name!r} is never accepted")


def read_transitions(text, source, states, symbols):
    """from ; symbol ; to, as one byte a cell at state * symbols + symbol, NO_TRANSITION where none is given."""
    state_numbers = {state.name: number for number, state in enumerate(states)}
    symbol_numbers = {symbol.name: number for number, symbol in enumerate(symbols)}
    table = bytearray([NO_TRANSITION]) * (len(states) * len(symbols))
    for where, fields in data_fields(text, source):
        if len(fields) != 3:
            raise MachineError(f"{where}: expected 'from state ; symbol ; to state'")
        from_state, symbol, to_state = fields
        for name, numbers in ((from_state, state_numbers), (symbol, symbol_numbers), (to_state, state_numbers)):
            if name not in numbers:
                raise MachineError(f"{where}: no state or symbol {name!r}")
        cell = state_numbers[from_state] * len(symbols) + symbol_numbers[symbol]
        if table[cell] != NO_TRANSITION:
            raise MachineError(f"{where}: a second transition from {from_state} on {symbol}")
        table[cell] = state_numbers[to_state]
    return bytes(table)


# --- C++ ---


def quoted(names):
    """Names as C++ string literals. Unicode's names are ASCII letters, digits, |, / and spaces; anything else could
    break out of a literal, so it stops the build."""
    names = list(names)
    for name in names:
        if not re.fullmatch(r"[A-Za-z0-9_|/ ]+", name):
            raise MachineError(f"{name!r} is not a name to write into C++")
    return ", ".join(f'"{name}"' for name in names)


def state_lines(states):
    lines = []
    for state in states:
        lines.append(
            f"    {{.accepting = BreakState::Accepting::{ACCEPTING_NAMES[state.accepting]}, "
            f".acceptingLookahead = 0x{state.accepting_lookahead:02X}, .lookahead = 0x{state.lookahead:02X}, "
            f".mandatory = {'true' if state.mandatory else 'false'}}},"
        )
    return "\n".join(lines)


def write_header(variable, source):
    return f"""// Generated by tools/generate_break_machine.py from {source}: do not edit.
#pragma once

#include "unicode/break_machine.h"

namespace unicode {{

extern const BreakMachine {variable};

}} // namespace unicode
"""


def write_source(variable, header, source, machine):
    symbols, states, lookaheads, trie, transitions, end_of_text = machine
    start = next(number for number, state in enumerate(states) if state.name == START)
    return f"""// Generated by tools/generate_break_machine.py from {source}: do not edit.
#include "{header}"

#include <array>
#include <cstdint>
#include <string_view>

namespace unicode {{

namespace {{

{generate_unicode.trie_arrays(trie)}

static_assert(BreakMachine::maxLookaheads == {MAX_LOOKAHEADS});

constexpr {generate_unicode.trie_definition("symbolTrie", trie)}

constexpr std::array<std::uint8_t, {len(transitions)}> transitions{{
{generate_unicode.array_lines(transitions, 2)}
}};

constexpr std::array<BreakState, {len(states)}> states{{{{
{state_lines(states)}
}}}};

constexpr std::array<std::string_view, {len(symbols)}> symbolNames{{{quoted(symbol.name for symbol in symbols)}}};
constexpr std::array<std::string_view, {len(states)}> stateNames{{{quoted(state.name for state in states)}}};
constexpr std::array<std::string_view, {len(lookaheads)}> lookaheadNames{{{quoted(lookaheads)}}};

}} // namespace

const BreakMachine {variable}{{
    .symbols = symbolTrie,
    .transitions = transitions,
    .states = states,
    .symbolNames = symbolNames,
    .stateNames = stateNames,
    .lookaheadNames = lookaheadNames,
    .start = {start},
    .endOfText = {end_of_text},
}};

}} // namespace unicode
"""


def read_machine(ucd_folder, machine_folder, prefix):
    properties = read_properties(ucd_folder)
    texts = {}
    for part in ("Symbols", "States", "Transitions"):
        texts[part] = (machine_folder / f"{prefix}{part}" / f"{prefix}{part}.txt").read_text(encoding="utf-8")
    symbols = read_symbols(texts["Symbols"], f"{prefix}Symbols.txt", properties)
    values, end_of_text = symbol_values(symbols, f"{prefix}Symbols.txt")
    states, lookaheads = read_states(texts["States"], f"{prefix}States.txt")
    transitions = read_transitions(texts["Transitions"], f"{prefix}Transitions.txt", states, symbols)
    trie = code_point_trie.build(list(values))
    return symbols, states, lookaheads, trie, transitions, end_of_text


def generate(ucd_folder, machine_folder, prefix, name, output_folder):
    machine = read_machine(ucd_folder, machine_folder, prefix)
    variable = generate_unicode.camel_case(name, capitalize_first=False)
    source = f"{prefix}Symbols.txt, {prefix}States.txt, {prefix}Transitions.txt"
    header = f"{output_folder.name}/{name}.h"
    output_folder.mkdir(parents=True, exist_ok=True)
    (output_folder / f"{name}.h").write_text(write_header(variable, source), encoding="utf-8", newline="\n")
    (output_folder / f"{name}.cpp").write_text(
        write_source(variable, header, source, machine), encoding="utf-8", newline="\n"
    )
    symbols, states, _, trie, transitions, _ = machine
    print(
        f"generate_break_machine.py: {name}: {len(symbols)} symbols, {len(states)} states, "
        f"{trie.size_in_bytes()} + {len(transitions)} bytes"
    )


def main(arguments):
    if len(arguments) != 5 or not re.fullmatch(r"[a-z][a-z0-9_]*", arguments[3]):
        print("usage: python -I tools/generate_break_machine.py <UCD folder> <machine folder> <Prefix> <snake_name>")
        print("       <output folder>")
        return 2
    ucd_folder, machine_folder, prefix, name, output_folder = arguments
    try:
        generate(Path(ucd_folder), Path(machine_folder), prefix, name, Path(output_folder))
    except (MachineError, generate_unicode.GenerateError, code_point_trie.TrieError) as error:
        print(f"generate_break_machine.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
