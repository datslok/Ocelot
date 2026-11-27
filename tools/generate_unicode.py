"""Generates a Unicode table as C++: reads a file of code point ranges in the UCD's format, stores one value a code
point in a trie (tools/code_point_trie.py) and writes <name>.h and <name>.cpp, read by src/unicode/code_point_trie.h.

CMake runs it at build time:
    python -I tools/generate_unicode.py <ranges file> <name> <output folder>
        [--binary <Property_Name> | --numeric <PropertyValueAliases.txt> <property alias>]
The C++ names come from <name>, in namespace unicode (docs/architecture/unicode.md): line_break gives
enum class LineBreak, lineBreak(codePoint), lineBreakNames and lineBreakTrie. With --binary the file names several
properties, as emoji-data.txt and DerivedCoreProperties.txt do: the lines naming that one are Yes, the rest No, and the function is
isExtendedPictographic(codePoint), returning bool. With --numeric the values are numbers, as
extracted/DerivedCombiningClass.txt's, stored as they are: canonical_combining_class gives
canonicalCombiningClass(codePoint), returning std::uint8_t; an @missing line's value, a name there, is read as its
number in PropertyValueAliases.txt.
"""

import re
import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import code_point_trie  # noqa: E402

MISSING_PREFIX = "# @missing:"
NUMBERS_A_LINE = 16
# A numeric value is stored in the trie's one byte.
LARGEST_NUMBER = 255
EVERY_CODE_POINT = (0, code_point_trie.CODE_POINT_LIMIT - 1)


class GenerateError(Exception):
    pass


def parse_code_points(text, where):
    """"0041" or "0041..005A" as (first, last)."""
    parts = text.split("..")
    if len(parts) > 2 or not all(re.fullmatch(r"[0-9A-F]{4,6}", part) for part in parts):
        raise GenerateError(f"{where}: {text!r} is not a code point or range")
    first, last = int(parts[0], 16), int(parts[-1], 16)
    if first > last or last >= code_point_trie.CODE_POINT_LIMIT:
        raise GenerateError(f"{where}: {text!r} is not a range of code points")
    return first, last


def parse_line(line, where, numeric=False):
    """(first, last, value) of one "range ; value" line, its comment gone. Values become C++ names as written, so each
    must be a name; a numeric file's may be decimal numbers too."""
    fields = [field.strip() for field in line.split("#", 1)[0].split(";")]
    value_pattern = r"[A-Za-z][A-Za-z0-9_]*|[0-9]+" if numeric else r"[A-Za-z][A-Za-z0-9_]*"
    if len(fields) != 2 or not re.fullmatch(value_pattern, fields[1]):
        raise GenerateError(f"{where}: expected 'code points ; value', got {line!r}")
    first, last = parse_code_points(fields[0], where)
    return first, last, fields[1]


def field_count(line):
    return len(line.split("#", 1)[0].split(";"))


def read_lines(text, source, binary_only=False, numeric=False):
    """The file's @missing lines and its data lines, each as parsed ranges in file order. With binary_only, lines of
    three fields are left out: files of binary properties also list enumerated ones as "range ; property ; value", as
    DerivedCoreProperties.txt lists Indic_Conjunct_Break (UAX #44 §4.2.4, https://www.unicode.org/reports/tr44/)."""
    missing = []
    data = []
    for number, line in enumerate(text.splitlines(), start=1):
        where = f"{source}:{number}"
        if line.startswith(MISSING_PREFIX):
            content = line[len(MISSING_PREFIX) :]
            if not (binary_only and field_count(content) == 3):
                missing.append(parse_line(content, where, numeric))
        elif line.split("#", 1)[0].strip() and not (binary_only and field_count(line) == 3):
            data.append(parse_line(line, where, numeric))
    return missing, data


def check_every_code_point(ranges, source):
    covered = bytearray(code_point_trie.CODE_POINT_LIMIT)
    for first, last, _ in ranges:
        covered[first : last + 1] = b"\x01" * (last - first + 1)
    left_out = covered.find(0)
    if left_out != -1:
        raise GenerateError(f"{source}: no @missing line, and U+{left_out:04X} is not listed")


def enumerated_ranges(text, source):
    """The file's ranges, its @missing lines first as defaults in file order, then its data lines. In the UCD a later
    @missing line overrides an earlier one where they overlap (UAX #44 §4.2.10,
    https://www.unicode.org/reports/tr44/#Missing_Conventions); data lines override both. A file without @missing
    lines must list every code point itself, as DerivedGeneralCategory.txt does."""
    missing, data = read_lines(text, source)
    return in_file_order(missing, data, source)


def in_file_order(missing, data, source):
    """The @missing lines then the data lines. The first @missing line must cover every code point; without any, the
    data lines must."""
    if not missing:
        check_every_code_point(data, source)
        return data
    if missing[0][:2] != EVERY_CODE_POINT:
        raise GenerateError(f"{source}: the first @missing line must cover 0000..10FFFF")
    return missing + data


def value_numbers(aliases_text, property_alias):
    """{value name: number} of a numeric property in PropertyValueAliases.txt, whose lines for one read
    "ccc; 0; NR ; Not_Reordered": the number, then the value's names."""
    numbers = {}
    for line in aliases_text.splitlines():
        fields = [field.strip() for field in line.split("#", 1)[0].split(";")]
        if len(fields) >= 3 and fields[0] == property_alias and fields[1].isdigit():
            for name in fields[2:]:
                numbers[name] = int(fields[1])
    if not numbers:
        raise GenerateError(f"PropertyValueAliases.txt: no numeric values of {property_alias}")
    return numbers


def numeric_ranges(text, source, numbers):
    """A numeric property's ranges in the order enumerated_ranges reads them, each value its number: a data line's as
    written, a name (an @missing line's) through numbers. Refused past what the trie's byte holds."""
    missing, data = read_lines(text, source, numeric=True)
    ranges = []
    for first, last, value in in_file_order(missing, data, source):
        number = int(value) if value.isdigit() else numbers.get(value)
        if number is None or number > LARGEST_NUMBER:
            raise GenerateError(f"{source}: {value!r} is not a number of 0 to {LARGEST_NUMBER} or a value's name")
        ranges.append((first, last, number))
    return ranges


def binary_ranges(text, source, property_name):
    """One binary property of a file listing several, as emoji-data.txt and DerivedCoreProperties.txt: its lines are
    Yes, and "All omitted code points have <property>=No", as the file says of each."""
    _, data = read_lines(text, source, binary_only=True)
    picked = [(first, last, "Yes") for first, last, value in data if value == property_name]
    if not picked:
        raise GenerateError(f"{source}: no lines for {property_name}")
    return [(*EVERY_CODE_POINT, "No")] + picked


def value_names(ranges):
    """Every value named, in the order first named: the first range's value is 0."""
    names = []
    for _, _, name in ranges:
        if name not in names:
            names.append(name)
    return names


def values_of(ranges, names):
    numbers = {name: number for number, name in enumerate(names)}
    values = [0] * code_point_trie.CODE_POINT_LIMIT
    for first, last, name in ranges:
        values[first : last + 1] = [numbers[name]] * (last - first + 1)
    return values


def camel_case(name, capitalize_first):
    words = name.split("_")
    joined = words[0] + "".join(word.capitalize() for word in words[1:])
    return joined[0].upper() + joined[1:] if capitalize_first else joined


def array_lines(numbers, width):
    """The numbers as lines of C++ initializers, each number padded to width hex digits."""
    lines = []
    for start in range(0, len(numbers), NUMBERS_A_LINE):
        line = ", ".join(f"0x{number:0{width}X}" for number in numbers[start : start + NUMBERS_A_LINE])
        lines.append(f"    {line},")
    return "\n".join(lines)


def enumerated_declarations(name, names):
    """An enum of the values, spelt as the file spells them (rule 4: spec terms keep the spec's names), their names
    as text, and the lookup."""
    enum_name = camel_case(name, capitalize_first=True)
    variable = camel_case(name, capitalize_first=False)
    enumerators = "\n".join(f"    {value}," for value in names)
    quoted = ", ".join(f'"{value}"' for value in names)
    return f"""enum class {enum_name} : std::uint8_t {{
{enumerators}
}};

// Each value's name as the source file spells it, indexed by the enum's value.
inline constexpr std::array<std::string_view, {len(names)}> {variable}Names{{{quoted}}};

extern const CodePointTrie {variable}Trie;

inline {enum_name} {variable}(char32_t codePoint) {{
    return static_cast<{enum_name}>({variable}Trie.get(codePoint));
}}

inline std::string_view nameOf({enum_name} value) {{
    return {variable}Names[static_cast<std::uint8_t>(value)];
}}"""


def binary_declarations(name):
    variable = camel_case(name, capitalize_first=False)
    function = "is" + camel_case(name, capitalize_first=True)
    return f"""extern const CodePointTrie {variable}Trie;

inline bool {function}(char32_t codePoint) {{
    return {variable}Trie.get(codePoint) != 0;
}}"""


def numeric_declarations(name):
    variable = camel_case(name, capitalize_first=False)
    return f"""extern const CodePointTrie {variable}Trie;

inline std::uint8_t {variable}(char32_t codePoint) {{
    return {variable}Trie.get(codePoint);
}}"""


def write_header(name, names, source, binary, numeric=False):
    if numeric:
        declarations = numeric_declarations(name)
    elif binary:
        declarations = binary_declarations(name)
    else:
        declarations = enumerated_declarations(name, names)
    return f"""// Generated by tools/generate_unicode.py from {source}: do not edit.
#pragma once

#include "unicode/code_point_trie.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace unicode {{

{declarations}

}} // namespace unicode
"""


def trie_arrays(trie):
    """The trie's arrays as C++, for an unnamed namespace, with asserts that the reader's layout is the one built."""
    return f"""// The layout tools/code_point_trie.py built this trie for.
static_assert(CodePointTrie::blockShift == {code_point_trie.BLOCK_SHIFT});
static_assert(CodePointTrie::chunkShift == {code_point_trie.CHUNK_SHIFT});

constexpr std::array<std::uint16_t, {len(trie.index)}> index{{
{array_lines(trie.index, 4)}
}};

constexpr std::array<std::uint16_t, {len(trie.chunks)}> chunks{{
{array_lines(trie.chunks, 4)}
}};

constexpr std::array<std::uint8_t, {len(trie.data)}> data{{
{array_lines(trie.data, 2)}
}};"""


def trie_definition(variable, trie):
    """A CodePointTrie named variable over the arrays trie_arrays wrote."""
    return f"""CodePointTrie {variable}{{
    .index = index,
    .chunks = chunks,
    .data = data,
    .highStart = 0x{trie.high_start:X},
    .highValue = 0x{trie.high_value:02X},
}};"""


def write_source(name, trie, source, header):
    variable = camel_case(name, capitalize_first=False)
    return f"""// Generated by tools/generate_unicode.py from {source}: do not edit.
#include "{header}"

namespace unicode {{

namespace {{

{trie_arrays(trie)}

}} // namespace

const {trie_definition(variable + "Trie", trie)}

}} // namespace unicode
"""


def generate(ranges_file, name, output_folder, binary_property=None, numbers=None):
    """numbers is {value name: number} for a numeric property (value_numbers), else None."""
    source = ranges_file.name
    text = ranges_file.read_text(encoding="utf-8")
    numeric = numbers is not None
    if numeric:
        ranges = numeric_ranges(text, source, numbers)
        # Each number stands for itself: names listing 0 to the largest, in order.
        names = list(range(LARGEST_NUMBER + 1))
    elif binary_property is None:
        ranges = enumerated_ranges(text, source)
        names = value_names(ranges)
    else:
        ranges = binary_ranges(text, source, binary_property)
        names = value_names(ranges)
    values = values_of(ranges, names)
    trie = code_point_trie.build(values)
    output_folder.mkdir(parents=True, exist_ok=True)
    header = f"{output_folder.name}/{name}.h"
    binary = binary_property is not None
    (output_folder / f"{name}.h").write_text(
        write_header(name, names, source, binary, numeric), encoding="utf-8", newline="\n"
    )
    (output_folder / f"{name}.cpp").write_text(
        write_source(name, trie, source, header), encoding="utf-8", newline="\n"
    )
    print(f"generate_unicode.py: {name}: {len(set(values))} values, {trie.size_in_bytes()} bytes")


def main(arguments):
    binary_property = None
    aliases = None
    if len(arguments) == 5 and arguments[3] == "--binary":
        binary_property = arguments[4]
        arguments = arguments[:3]
    elif len(arguments) == 6 and arguments[3] == "--numeric":
        aliases = (Path(arguments[4]), arguments[5])
        arguments = arguments[:3]
    if len(arguments) != 3 or not re.fullmatch(r"[a-z][a-z0-9_]*", arguments[1]):
        print("usage: python -I tools/generate_unicode.py <ranges file> <snake_case_name> <output folder>")
        print("       [--binary <Property_Name> | --numeric <PropertyValueAliases.txt> <property alias>]")
        return 2
    try:
        numbers = None
        if aliases is not None:
            numbers = value_numbers(aliases[0].read_text(encoding="utf-8"), aliases[1])
        generate(Path(arguments[0]), arguments[1], Path(arguments[2]), binary_property, numbers)
    except (GenerateError, code_point_trie.TrieError) as error:
        print(f"generate_unicode.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
