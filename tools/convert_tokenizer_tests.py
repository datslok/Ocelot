"""Converts html5lib-tests' tokenizer tests (JSON, tokenizer/*.test) into one plain file of lines that
tests/html5lib_tokenizer_test.cpp reads without a JSON parser (docs/research/HTML_TOKENIZER.md, "The tests").

CMake runs it at build time:
    python -I tools/convert_tokenizer_tests.py <tokenizer folder> <output file>

Each test becomes:
    test "<file>" <index> "<description>"
    input "<text>"
    state <name>                    one line per initial state, by the names below
    lastStartTag "<name>"           when the test sets one
    token <kind> <fields>           the expected tokens, adjacent characters joined
    error <code> <line> <column>    the expected parse errors, in order
    end
A string is quoted; inside, printable ASCII stands for itself except " and backslash, and every other UTF-16 code unit
is \\uXXXX, so lone surrogates and NUL survive. A missing DOCTYPE field is null. Tokens:
    token DOCTYPE <name> <public id> <system id> <force-quirks 0 or 1>
    token StartTag <name> <self-closing 0 or 1> <attribute name> <value> ...    attributes sorted by name
    token EndTag <name>
    token Comment <data>
    token Character <data>
    token ProcessingInstruction <target> <data>
xmlViolation.test is left out: it expects the spec's infoset coercion, not the tokenizer's output.
"""

import json
import re
import sys
from pathlib import Path

SKIPPED_FILES = {"xmlViolation.test"}

# html5lib's names for the initial states, and ours (html::State's names).
STATES = {
    "Data state": "data",
    "PLAINTEXT state": "plaintext",
    "RCDATA state": "rcdata",
    "RAWTEXT state": "rawtext",
    "Script data state": "scriptData",
    "CDATA section state": "cdataSection",
}

# doubleEscaped tests write their strings with \uHHHH escapes still in them, for lone surrogates JSON cannot carry.
DOUBLE_ESCAPE = re.compile(r"\\u([0-9A-Fa-f]{4})")


class ConvertError(Exception):
    pass


def utf16_units(text):
    """A Python string's UTF-16 code units: a code point past U+FFFF as its surrogate pair, a lone surrogate as
    itself."""
    for character in text:
        code = ord(character)
        if code > 0xFFFF:
            offset = code - 0x10000
            yield 0xD800 + (offset >> 10)
            yield 0xDC00 + (offset & 0x3FF)
        else:
            yield code


def quoted(text):
    """A string in the output's quoted form."""
    if text is None:
        return "null"
    parts = []
    for unit in utf16_units(text):
        if 0x20 <= unit <= 0x7E and unit not in (ord('"'), ord("\\")):
            parts.append(chr(unit))
        else:
            parts.append(f"\\u{unit:04X}")
    return '"' + "".join(parts) + '"'


def unescape(text, double_escaped):
    if not double_escaped or text is None:
        return text
    return DOUBLE_ESCAPE.sub(lambda match: chr(int(match.group(1), 16)), text)


def joined_characters(tokens):
    """The expected tokens with adjacent Character tokens joined, as the README says they already are."""
    result = []
    for token in tokens:
        if token[0] == "Character" and result and result[-1][0] == "Character":
            result[-1] = ["Character", result[-1][1] + token[1]]
        else:
            result.append(list(token))
    return result


def token_line(token, double_escaped):
    kind = token[0]

    def text(value):
        return quoted(unescape(value, double_escaped))

    if kind == "DOCTYPE":
        _, name, public_id, system_id, correctness = token
        return f"token DOCTYPE {text(name)} {text(public_id)} {text(system_id)} {0 if correctness else 1}"
    if kind == "StartTag":
        name, attributes = token[1], token[2]
        self_closing = 1 if len(token) > 3 and token[3] else 0
        fields = [f"token StartTag {text(name)} {self_closing}"]
        for attribute in sorted(attributes):
            fields.append(f"{text(attribute)} {text(attributes[attribute])}")
        return " ".join(fields)
    if kind == "EndTag":
        return f"token EndTag {text(token[1])}"
    if kind in ("Comment", "Character"):
        return f"token {kind} {text(token[1])}"
    if kind == "ProcessingInstruction":
        return f"token ProcessingInstruction {text(token[1])} {text(token[2])}"
    raise ConvertError(f"unknown token kind {kind!r}")


def test_lines(file_name, index, test):
    double_escaped = test.get("doubleEscaped", False)
    lines = [f"test {quoted(file_name)} {index} {quoted(test['description'])}",
             f"input {quoted(unescape(test['input'], double_escaped))}"]
    for state in test.get("initialStates", ["Data state"]):
        if state not in STATES:
            raise ConvertError(f"{file_name} test {index}: unknown initial state {state!r}")
        lines.append(f"state {STATES[state]}")
    if "lastStartTag" in test:
        lines.append(f"lastStartTag {quoted(test['lastStartTag'])}")
    for token in joined_characters(test["output"]):
        lines.append(token_line(token, double_escaped))
    for error in test.get("errors", []):
        lines.append(f"error {error['code']} {error['line']} {error['col']}")
    lines.append("end")
    return lines


def convert(folder):
    """Every test of every .test file in folder, by file name, as the output's lines."""
    lines = []
    for path in sorted(Path(folder).glob("*.test")):
        if path.name in SKIPPED_FILES:
            continue
        tests = json.loads(path.read_text(encoding="utf-8")).get("tests")
        if tests is None:
            raise ConvertError(f"{path.name}: no \"tests\" list")
        for index, test in enumerate(tests):
            lines.extend(test_lines(path.name, index, test))
    return lines


def main(arguments):
    if len(arguments) != 2:
        print("usage: convert_tokenizer_tests.py <tokenizer folder> <output file>", file=sys.stderr)
        return 2
    folder, output = arguments
    try:
        lines = convert(folder)
    except (OSError, ValueError, KeyError, ConvertError) as error:
        print(f"convert_tokenizer_tests.py: {error}", file=sys.stderr)
        return 1
    Path(output).parent.mkdir(parents=True, exist_ok=True)
    Path(output).write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
