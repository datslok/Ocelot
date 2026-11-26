"""Tests of tools/generate_break_machine.py: its UnicodeSet evaluator, the symbols' partition of the code points, and
its reading of the states and transitions. The machine it writes for Unicode 18.0 is checked by
tests/line_break_machine_test.cpp.

Run from the repo root: python -I tools/test_generate_break_machine.py
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_break_machine as machine  # noqa: E402
import generate_unicode  # noqa: E402
from generate_break_machine import MachineError  # noqa: E402

# A small Line_Break: A to Z alphabetic, digits numeric, space a space, U+25CC alphabetic too, the rest unknown.
LINE_BREAK = (
    "# @missing: 0000..10FFFF; XX\n0020 ; SP\n0030..0039 ; NU\n0041..005A ; AL\n25CC ; AL\n"
)
LINE_BREAK_ALIASES = "lb ; AL ; Alphabetic\nlb ; NU ; Numeric\nlb ; SP ; Space\nlb ; XX ; Unknown\n"
# A small General_Category: digits Nd, letters Lu, the rest Cn; L is a group, as in PropertyValueAliases.txt.
CATEGORY = "0000..002F ; Cn\n0030..0039 ; Nd\n003A..0040 ; Cn\n0041..005A ; Lu\n005B..10FFFF ; Cn\n"
CATEGORY_ALIASES = (
    "gc ; Cn ; Unassigned\ngc ; L ; Letter # Ll | Lu\ngc ; Ll ; Lowercase_Letter\ngc ; Lu ; Uppercase_Letter\n"
    "gc ; Nd ; Decimal_Number ; digit\n"
)
PROPERTY_ALIASES = "gc ; General_Category\nlb ; Line_Break\n"
EVERYTHING = (1 << 0x110000) - 1


def bits(*code_points):
    return sum(1 << code_point for code_point in set(code_points))


def run(first, last):
    return ((1 << (last - first + 1)) - 1) << first


def properties():
    value_aliases = machine.read_value_aliases(LINE_BREAK_ALIASES + CATEGORY_ALIASES, "aliases.txt")
    ranges = {
        "lb": generate_unicode.enumerated_ranges(LINE_BREAK, "lb.txt"),
        "gc": generate_unicode.enumerated_ranges(CATEGORY, "gc.txt"),
    }
    return machine.make_properties(PROPERTY_ALIASES, "properties.txt", value_aliases, ranges)


PROPERTIES = properties()


def evaluate(expression):
    return machine.evaluate(expression, PROPERTIES, "test")


class Sets(unittest.TestCase):
    def test_property_by_long_or_short_names(self):
        self.assertEqual(evaluate(r"[\p{Line_Break=Numeric}]").code_points, run(0x30, 0x39))
        self.assertEqual(evaluate(r"[\p{lb=NU}]").code_points, run(0x30, 0x39))

    # UAX #44 LM3: case, spaces, underscores and hyphens are ignored in property names and values.
    def test_loose_matching(self):
        self.assertEqual(evaluate(r"[\p{line-break = numeric}]").code_points, run(0x30, 0x39))

    def test_group_value(self):
        self.assertEqual(evaluate(r"[\p{gc=Letter}]").code_points, run(0x41, 0x5A))

    def test_union_by_juxtaposition(self):
        self.assertEqual(evaluate(r"[\p{lb=NU} \p{lb=SP}]").code_points, run(0x30, 0x39) | bits(0x20))

    def test_difference_and_intersection(self):
        self.assertEqual(evaluate(r"[\p{lb=AL}-\p{gc=Lu}]").code_points, bits(0x25CC))
        self.assertEqual(evaluate(r"[\p{lb=AL}&\p{gc=Lu}]").code_points, run(0x41, 0x5A))

    # Operators at one level apply left to right: (AL - Lu) - [◌] is empty, AL - (Lu - [◌]) would not be.
    def test_left_to_right(self):
        self.assertEqual(evaluate(r"[\p{lb=AL}-\p{gc=Lu}-[◌]]").code_points, 0)

    def test_nested_sets_and_literals(self):
        self.assertEqual(evaluate(r"[[\p{lb=XX}-[\p{gc=Cn}]] [◌]]").code_points, bits(0x25CC))

    def test_strings(self):
        characters = evaluate("[[{eot}] [{LOOSE_IN}]]")
        self.assertEqual(characters.code_points, 0)
        self.assertEqual(characters.strings, {"eot", "LOOSE_IN"})

    def test_strings_follow_the_operators(self):
        self.assertEqual(evaluate("[[{eot}]-[{eot}]]").strings, set())
        self.assertEqual(evaluate("[[{eot}]&[{other}]]").strings, set())


class SetsRefused(unittest.TestCase):
    def assert_refused(self, expression):
        with self.assertRaises(MachineError):
            evaluate(expression)

    def test_unknown_property(self):
        self.assert_refused(r"[\p{Script=Latin}]")

    def test_unknown_value(self):
        self.assert_refused(r"[\p{lb=Alphabetical}]")

    def test_unclosed(self):
        self.assert_refused(r"[\p{lb=AL}")

    def test_trailing_text(self):
        self.assert_refused(r"[\p{lb=AL}] x")

    def test_operator_without_operand(self):
        self.assert_refused(r"[\p{lb=AL}-]")

    # ICU refuses [A - B C]: which binds first is unclear.
    def test_union_mixed_with_operators(self):
        self.assert_refused(r"[\p{lb=AL}-\p{gc=Lu} [◌]]")

    # A range such as [a-z] is not used by the machine files: refused, not misread as a difference.
    def test_range_of_literals(self):
        self.assert_refused("[a-z]")

    def test_escape_other_than_p(self):
        self.assert_refused(r"[\N{SPACE}]")


SYMBOLS = """# a comment
AL ; [\\p{lb=AL}-[◌]] ;
AL_DottedCircle ; [◌] ;
NU ; [\\p{lb=NU}] ;
Other|eot ; [\\p{lb=SP} \\p{lb=XX} [{eot}]] ;
SHADOW ; [[{SHADOW}]] ;
DIGIT_LIKE ; [[{DIGIT_LIKE}]] ; NU
"""


def read_symbols(text):
    return machine.read_symbols(text, "symbols.txt", PROPERTIES)


class Symbols(unittest.TestCase):
    def test_names_and_order(self):
        symbols = read_symbols(SYMBOLS)
        self.assertEqual(
            [symbol.name for symbol in symbols], ["AL", "AL_DottedCircle", "NU", "Other|eot", "SHADOW", "DIGIT_LIKE"]
        )
        self.assertEqual(symbols[5].equivalent, "NU")
        self.assertIsNone(symbols[0].equivalent)

    def test_each_code_point_one_symbol(self):
        values, end_of_text = machine.symbol_values(read_symbols(SYMBOLS), "symbols.txt")
        self.assertEqual(values[ord("A")], 0)
        self.assertEqual(values[0x25CC], 1)
        self.assertEqual(values[ord("7")], 2)
        self.assertEqual(values[ord(" ")], 3)
        self.assertEqual(values[0x10FFFF], 3)
        self.assertEqual(end_of_text, 3)

    # The user's pick: a dictionary symbol's characters go to its non-dictionary equivalent symbol.
    def test_dictionary_symbol_moved_to_its_equivalent(self):
        text = SYMBOLS.replace("NU ; [\\p{lb=NU}] ;", "NU ; [[{NU}]] ;").replace(
            "DIGIT_LIKE ; [[{DIGIT_LIKE}]] ; NU", "DIGIT_LIKE ; [\\p{lb=NU}] ; NU"
        )
        values, _ = machine.symbol_values(read_symbols(text), "symbols.txt")
        self.assertEqual(values[ord("7")], 2)

    # A dictionary symbol may be its own equivalent (the paper's note): nothing moves.
    def test_equivalent_itself(self):
        text = SYMBOLS.replace("NU ; [\\p{lb=NU}] ;", "NU ; [\\p{lb=NU}] ; NU")
        values, _ = machine.symbol_values(read_symbols(text), "symbols.txt")
        self.assertEqual(values[ord("7")], 2)


class SymbolsRefused(unittest.TestCase):
    def assert_refused(self, text):
        with self.assertRaises(MachineError):
            machine.symbol_values(read_symbols(text), "symbols.txt")

    def test_code_point_in_two_symbols(self):
        self.assert_refused(SYMBOLS + "MORE ; [◌] ;\n")

    def test_code_point_in_none(self):
        self.assert_refused(SYMBOLS.replace("AL_DottedCircle ; [◌] ;\n", ""))

    def test_string_in_two_symbols(self):
        self.assert_refused(SYMBOLS + "MORE ; [[{SHADOW}]] ;\n")

    def test_no_end_of_text(self):
        self.assert_refused(SYMBOLS.replace(" [{eot}]", ""))

    def test_duplicate_name(self):
        self.assert_refused(SYMBOLS + "AL ; [[{MORE}]] ;\n")

    def test_unknown_equivalent(self):
        self.assert_refused(SYMBOLS.replace("; NU", "; NUMBER"))

    def test_too_few_fields(self):
        self.assert_refused(SYMBOLS + "MORE\n")


STATES = """# a comment
START ; No ;  ;
BK ; Yes ;  ; Mandatory
AL ; Yes ;  ;
SP IS ; No ; ZW / CM ;
ZW CM ; ZW / CM ;  ;
"""


class States(unittest.TestCase):
    def test_fields(self):
        states, lookaheads = machine.read_states(STATES, "states.txt")
        self.assertEqual(lookaheads, ["ZW / CM"])
        self.assertEqual([state.name for state in states], ["START", "BK", "AL", "SP IS", "ZW CM"])
        self.assertEqual(states[0], machine.State("START", machine.NO, machine.NO_LOOKAHEAD, machine.NO_LOOKAHEAD, False))
        self.assertEqual(states[1], machine.State("BK", machine.YES, machine.NO_LOOKAHEAD, machine.NO_LOOKAHEAD, True))
        self.assertEqual(states[3], machine.State("SP IS", machine.NO, machine.NO_LOOKAHEAD, 0, False))
        self.assertEqual(states[4], machine.State("ZW CM", machine.LOOKAHEAD, 0, machine.NO_LOOKAHEAD, False))


class StatesRefused(unittest.TestCase):
    def assert_refused(self, text):
        with self.assertRaises(MachineError):
            machine.read_states(text, "states.txt")

    def test_no_start(self):
        self.assert_refused(STATES.replace("START", "BEGIN"))

    def test_duplicate_state(self):
        self.assert_refused(STATES + "AL ; No ;  ;\n")

    def test_unknown_break_type(self):
        self.assert_refused(STATES + "WORD ; Yes ;  ; Letter\n")

    # A lookahead accepted but never recorded could never break, and one recorded but never accepted is a typo.
    def test_lookahead_never_recorded(self):
        self.assert_refused(STATES.replace("SP IS ; No ; ZW / CM ;", "SP IS ; No ;  ;"))

    def test_lookahead_never_accepted(self):
        self.assert_refused(STATES.replace("ZW CM ; ZW / CM ;  ;", "ZW CM ; No ;  ;"))

    def test_too_few_fields(self):
        self.assert_refused(STATES + "MORE ; Yes\n")

    # A breaker keeps its lookahead slots without allocating: a machine needing more is refused.
    def test_too_many_lookaheads(self):
        # STATES has one already.
        lines = "".join(f"R{n} ; No ; L{n} ;\nA{n} ; L{n} ;  ;\n" for n in range(machine.MAX_LOOKAHEADS - 1))
        machine.read_states(STATES + lines, "states.txt")
        lines += "R9 ; No ; L9 ;\nA9 ; L9 ;  ;\n"
        self.assert_refused(STATES + lines)


TRANSITIONS = """# a comment
START ; AL ; AL
AL ; AL ; AL
AL ; Other|eot ; BK
"""


class Transitions(unittest.TestCase):
    def setUp(self):
        self.states, _ = machine.read_states(STATES, "states.txt")
        self.symbols = read_symbols(SYMBOLS)

    def read(self, text):
        return machine.read_transitions(text, "transitions.txt", self.states, self.symbols)

    # Indexed state * symbols + symbol, as ICU4X's rule_segmenter_v2.rs; the rest marked as no transition.
    def test_table(self):
        table = self.read(TRANSITIONS)
        symbol_count = len(self.symbols)
        self.assertEqual(len(table), len(self.states) * symbol_count)
        self.assertEqual(table[0 * symbol_count + 0], 2)
        self.assertEqual(table[2 * symbol_count + 0], 2)
        self.assertEqual(table[2 * symbol_count + 3], 1)
        self.assertEqual(table.count(machine.NO_TRANSITION), len(table) - 3)

    def test_unknown_state(self):
        with self.assertRaises(MachineError):
            self.read(TRANSITIONS + "NOWHERE ; AL ; AL\n")

    def test_unknown_symbol(self):
        with self.assertRaises(MachineError):
            self.read(TRANSITIONS + "AL ; ALPHA ; AL\n")

    def test_two_transitions_on_one_symbol(self):
        with self.assertRaises(MachineError):
            self.read(TRANSITIONS + "AL ; AL ; BK\n")


class Names(unittest.TestCase):
    def test_quoted(self):
        self.assertEqual(machine.quoted(["ZW / CM", "BK|NL|eot"]), '"ZW / CM", "BK|NL|eot"')

    # Names are written into C++ string literals as they are: a quote or backslash would break out of one.
    def test_unsafe_name_refused(self):
        with self.assertRaises(MachineError):
            machine.quoted(['A"B'])


if __name__ == "__main__":
    unittest.main()
