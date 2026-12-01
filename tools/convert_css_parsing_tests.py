"""Converts css-parsing-tests (JSON) into one plain file of lines that tests/css_parsing_tests_test.cpp reads without a
JSON parser (docs/research/CSS_SYNTAX.md, "The tests").

CMake runs it at build time:
    python -I tools/convert_css_parsing_tests.py <css-parsing-tests folder> <output file>

Each test becomes:
    test "<file>" <index>
    input "<text>"
    unicodeRanges                   when the expected values hold a unicode-range token (below)
    expect <item>                   one line per component value, nested ones indented two spaces a level
    end
Strings are quoted as tools/convert_tokenizer_tests.py quotes them. Items:
    ident "<value>"   function "<name>"   at-keyword "<value>"   hash "<value>" id|unrestricted
    string "<value>"   url "<value>"   bad-string   bad-url   delim "<code point>"
    number "<text>" <value> integer|number      percentage "<text>" <value> integer|number
    dimension "<text>" <value> integer|number "<unit>"      unicode-range <start> <end>
    whitespace   CDO   CDC   colon   semicolon   comma   token )|]|}   block (|[|{
A function's and a block's contents follow on lines indented one level more. Values print as C's %.6g, -0 as 0.

The tests follow the 2021 CR of CSS Syntax 3; where today's draft differs, the expectation is made the draft's:
    - unicode-range tokens come only from "consume a token" with unicode ranges allowed (issue 8835), so tests that
      expect them run with it on (the unicodeRanges line); the C++ tests check that it is off by default.
    - "~=", "|=", "^=", "$=", "*=", "||" were single tokens before 2014; they are two delims now.
    - The errors eof-in-string and eof-in-url are parse errors, not tokens: the string or url is returned.
    - Single tests the draft changed, each in DRAFT_CHANGES with its reason.
"""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from convert_tokenizer_tests import quoted  # noqa: E402

# The files converted, in order; the parser's come with it (docs/research/CSS_SYNTAX.md, "The plan").
FILES = ["component_value_list.json"]

SIMPLE_TOKENS = {" ": "whitespace", ":": "colon", ";": "semicolon", ",": "comma", "<!--": "CDO", "-->": "CDC"}
BLOCKS = {"()": "(", "[]": "[", "{}": "{"}
# Errors that stand for a token, and errors that only report a parse error.
ERROR_TOKENS = {"bad-string": "bad-string", "bad-url": "bad-url", ")": "token )", "]": "token ]", "}": "token }"}
REPORTED_ONLY = {"eof-in-string", "eof-in-url"}


# Expected values today's draft changed: (file, test index) to (old item, new items) replacements at the top level.
DRAFT_CHANGES = {
    # https://drafts.csswg.org/css-syntax-3/#non-ascii-ident-code-point is a fixed list since issue 7129, without
    # U+0080 and U+0081: each is a delim.
    ("component_value_list", 6): [(["ident", chr(0x80) + chr(0x81)], [chr(0x80), chr(0x81)])],
}


class ConvertError(Exception):
    pass


def number(value):
    """A numeric value as C's %.6g prints it, so the C++ side prints the same; -0 as 0."""
    text = format(value, ".6g")
    return "0" if text == "-0" else text


def simple_lines(text):
    """A JSON string item: a simple token by its text, else delims, one a code point."""
    if text in SIMPLE_TOKENS:
        return [SIMPLE_TOKENS[text]]
    return [f"delim {quoted(character)}" for character in text]


def numeric_line(item):
    kind, representation, value, number_type = item[:4]
    line = f"{kind} {quoted(representation)} {number(value)} {number_type}"
    return line + f" {quoted(item[4])}" if kind == "dimension" else line


def value_lines(item, depth=0):
    """The lines one component value of the JSON makes, nested ones indented."""
    indent = "  " * depth
    if isinstance(item, str):
        return [indent + line for line in simple_lines(item)]
    kind = item[0]
    if kind in BLOCKS:
        return [f"{indent}block {BLOCKS[kind]}"] + list_lines(item[1:], depth + 1)
    if kind == "function":
        return [f"{indent}function {quoted(item[1])}"] + list_lines(item[2:], depth + 1)
    if kind == "error":
        if item[1] in REPORTED_ONLY:
            return []
        if item[1] not in ERROR_TOKENS:
            raise ConvertError(f"an error no token stands for: {item[1]}")
        return [indent + ERROR_TOKENS[item[1]]]
    if kind in ("number", "percentage", "dimension"):
        return [indent + numeric_line(item)]
    if kind == "hash":
        return [f"{indent}hash {quoted(item[1])} {item[2]}"]
    if kind == "unicode-range":
        return [f"{indent}unicode-range {item[1]} {item[2]}"]
    if kind in ("ident", "at-keyword", "string", "url"):
        return [f"{indent}{kind} {quoted(item[1])}"]
    raise ConvertError(f"an unknown component value: {kind}")


def list_lines(items, depth=0):
    return [line for item in items for line in value_lines(item, depth)]


def has_unicode_range(items):
    for item in items:
        if not isinstance(item, list):
            continue
        if item[0] == "unicode-range":
            return True
        if item[0] in BLOCKS and has_unicode_range(item[1:]):
            return True
        if item[0] == "function" and has_unicode_range(item[2:]):
            return True
    return False


def with_draft_changes(file_name, index, expected):
    """expected with DRAFT_CHANGES' replacements for this test, each old item required to be there."""
    changed = list(expected)
    for old, new in DRAFT_CHANGES.get((file_name, index), []):
        if old not in changed:
            raise ConvertError(f"{file_name} {index}: {old} is not among the expected values")
        at = changed.index(old)
        changed[at:at + 1] = new
    return changed


def test_lines(file_name, index, text, expected):
    expected = with_draft_changes(file_name, index, expected)
    lines = [f"test {quoted(file_name)} {index}", f"input {quoted(text)}"]
    if has_unicode_range(expected):
        lines.append("unicodeRanges")
    lines += [f"expect {line}" for line in list_lines(expected)]
    return lines + ["end"]


def file_lines(path):
    """A file's tests: its JSON is one list of input, expected pairs."""
    pairs = json.loads(path.read_text(encoding="utf-8"))
    if len(pairs) % 2 != 0:
        raise ConvertError(f"{path.name}: an input without its expected output")
    name = path.stem
    lines = []
    for index in range(len(pairs) // 2):
        lines += test_lines(name, index, pairs[2 * index], pairs[2 * index + 1])
    return lines


def main(arguments):
    if len(arguments) != 2:
        print("usage: convert_css_parsing_tests.py <css-parsing-tests folder> <output file>", file=sys.stderr)
        return 2
    folder, output = Path(arguments[0]), Path(arguments[1])
    try:
        lines = [line for name in FILES for line in file_lines(folder / name)]
    except ConvertError as error:
        print(f"convert_css_parsing_tests.py: {error}", file=sys.stderr)
        return 1
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
