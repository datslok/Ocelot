# Settings and commands

Covers: `src/core/`

Every tunable value described once (CLAUDE.md rule 11). Why it is shaped this way, and what shipped browsers do: `docs/research/SETTINGS_COMMANDS.md`.

## The visitor

One `visit(settings, SettingsVisitor&)` per settings struct names each field once; the settings file, the commands and the defaults' tests all walk it, so a new field needs only that line.

- `core::SettingsVisitor` (`core/settings_visitor.h`): public `field`, `choice`, `group`; a visitor implements the protected `visitNumber`, `visitInteger`, `visitBool`, `visitText`, `visitChoice`, `visitGroup`.
- Every other type is converted in the base, once, so visitors see five kinds:

| Field type | Seen as | Note |
|---|---|---|
| `double` | number | no `float`: it would save as its double's long text (`0.10000000149011612`) |
| any integer type | integer (`std::int64_t`) | written back only if changed, clamped to the type's range: a `uint64_t` past the int64 range is not cut by being looked at; a negative for an unsigned type becomes 0 |
| `bool` | itself | |
| `std::string` | text | capped at `TextLimits::maxBytes` (default 1024) |
| enum (`choice`) | index | values 0, 1, 2... matching a `std::array` of names |
| `group` | label and callback | a visitor may skip the contents |

- **Limits** (`NumberLimits`, `IntegerLimits`, `TextLimits`): `min` and `max` are hard (the file clamps to them, the tests check defaults inside them); `sliderMin` and `sliderMax` the useful range, defaulting to the hard limits, so a field without finite hard limits must give them; `unit`; `applies` (`FieldApplies::Live` or `AtStartup`, read once at start-up).
- `SettingsWalk` = `std::function<void(SettingsVisitor&)>`.
- **Keys** (`settingKey`): the label's runs of ASCII letters and digits in lower camel case, the first run lowered whole ("GPU validation" gives `gpuValidation`, "Target FPS" gives `targetFPS`); groups join with dots. ASCII only, so a key never depends on the C locale. Name labels after their members.

## The settings file

`core/settings_file`: one `key = value` line per changed field. Saving only differences lets an improved default reach everyone who never touched it; deleting a line restores the default.

| Function | Does |
|---|---|
| `captureSettings(walk)` | every field as `SettingEntry {key, value}`: numbers as the shortest text that reads back exactly (`std::to_chars`), integers in decimal, bools `true` or `false`, choices by name, text through `quotedText` |
| `quotedText(text)` | double quotes around it, `\"` `\\` `\n` `\r` `\t` escaped, so any text fits on one line |
| `applySettings(entries, walk, StartupFields)` | sets the named fields, a later entry for a key winning; clamps to hard limits; skips a value that is not wholly its kind (`1.5x`, `inf`, `nan`, an integer past int64, an unknown escape, text past `maxBytes`, rather than cut); `Keep` leaves start-up fields alone. A warning for each clamp, skip and key no field claims |
| `unknownEntries(entries, walk)` | the entries no field claims, in order: kept, so a newer build's lines survive an older build's save (Chromium keeps them; Ladybird drops them) |
| `formatSettingsText(current, defaults, kept)` | a one-line `#` header, each value whose text differs from its default's, then `kept` as they are. Text comparison is exact, as each value has one text |
| `parseSettingsText(text)` | `key = value` lines split at the first `=`, both sides trimmed; blanks and `#` lines skipped; `\r\n` accepted; a malformed line warned of by number |
| `parseSetOption(option)` | `--set`'s `key=value` the same way; `std::invalid_argument` when either side is empty |
| `readTextFile(path)` | the whole file, or nothing when it does not exist; `std::runtime_error` when it cannot be read |
| `writeTextFileAtomically(path, text)` | writes `<path>.tmp` beside it, then renames it over the path, so a crash leaves the old file or the new (Chromium's `ImportantFileWriter`); `std::runtime_error` when it cannot, the temp file removed |

**`SavedSettings(path, walk)`** loads and saves one browser's settings:

- `load(setOptions)` captures the defaults, then applies the file (start-up fields too), then the `--set` entries: the command line wins, as in every browser. The file's warnings come back prefixed with its name, never fatal; a `--set` that is not used exactly as given (clamped, skipped or unknown) throws `std::invalid_argument`, as whoever typed it is there.
- `save()` writes the changed values, then the unknown lines of the file as it is at that moment, so lines another copy saved meanwhile survive.
- `--set` values are as typed: `quoteTextValues` quotes a text field's value (`--set pipe=claude`), leaving the rest.
- The file is `settings.cfg` in the working folder for now (git-ignored, its `.tmp` too); a profile folder comes through `platform/`. Read once at start-up, written only on a save: nothing while running.

**For commands and tests**, in the same file, through the same visitors:

| Function | Does |
|---|---|
| `describeSettings(walk)` | `SettingDescription {key, value, kind, takes, atStartup}` in capture order; `kind` a `SettingKind`; `takes` for people: "number 0.25 to 5 (slider 0.25 to 3) x", "whole number 1 to 100", "true or false", "one of Light, Dark", "text up to 64 bytes"; a missing limit gives "from 0" or "up to 5" |
| `setSetting(walk, key, value)` | one field live, its value as typed (text quoted for it), as the file would set it; `SettingChange {outcome, value, message}` with `Set`, `Clamped`, `Refused`, `Unknown` or `AtStartupOnly`. The applying visitor counts refusals apart from clamps |
| `findLimitProblems(walk)` | each default outside its hard limits, each slider range not finite, ordered and within them, each text past its cap, each choice out of range: every real settings tree gets a test that it finds none |

## Commands

The browser's text interface (rule 11): scripts, tests and an agent drive a running browser by name and see the effect. Plan and sources: `docs/research/SETTINGS_COMMANDS.md`.

### The registry

`CommandRegistry` (`core/command_registry`), ported from GameEngine:

- `add(name, usage, description, handler)`: names are lower-case letters, digits and dashes, unique (`std::invalid_argument` otherwise); kept in name order. Built with `help` (`help` lists every usage and description, `help <name>` one); `help` points at its registry, so registries are not copyable.
- `execute(line)`: `splitCommandWords`, then the first word's handler on the rest (`CommandArguments`).
- **Splitting:** spaces and tabs; double quotes keep spaces and, inside them, a backslash escapes a quote or backslash; outside quotes a backslash is ordinary (Windows paths need no quoting); quotes join onto the surrounding word, as in a shell. `joinCommandWords` is the inverse, quoting only words that need it.
- **Errors are replies, never exceptions:** an empty line; an unknown name, with up to three suggestions from `closestNames` (candidates containing the text ignoring case, then those within edit distance of a third of its letters, at least two, against the whole candidate or its last dotted part); an unclosed quote; any `std::exception` a handler throws. An HTTP request's first line (`GET / HTTP/1.1`) is just an unknown command.
- `CommandReply {ok, text}` from `commandOk` and `commandError`. Wire form (`encodeReply`, `decodeReply`): `OK` or `ERROR`, a newline, the text; anything else decodes as an error holding what came.
- Case is ASCII only, never the C locale.

### Settings commands

`addSettingsCommands(registry, saved)` (`core/settings_commands`), on a `SavedSettings` that outlives the registry:

| Command | Does |
|---|---|
| `set <key> <value>`, `set <key>=<value>` | `setSetting`; replies the new value, or the clamp's reason; a refused value is an error; unknown key: the nearest keys; start-up field: refused, with the `--set` form to use or "save it" |
| `get [key or group]` | values |
| `list [key or group]` | values with what each takes and "read only at start-up" |
| `reset <key, group or all>` | defaults with `StartupFields::Keep`; says how many start-up fields it left |
| `save-settings` | `SavedSettings::save` |

A key or group: a group's name must end at a dot (`window` names `window.zoom`, `win` names nothing); `all` or nothing means every field. Each command walks the settings once or twice: its cost grows with the number of settings, never with pages.

## Tests

- `tests/settings_visitor_test.cpp`: keys, every kind seen and changed in order, groups around their contents, the conversions at their edges (a `uint64_t` past int64 kept, clamps both ways, negatives to 0), slider ranges.
- `tests/settings_file_test.cpp`: each kind captured and applied, shortest numbers, quoting, clamps and skips with their warnings, unknown keys warned of and kept, start-up fields kept, the file's text, parsing and its warnings, a round trip of every kind, `--set` parsing and refusals, the atomic write, loading's layers and saving's kept lines, `--set` text as typed, `describeSettings`' kinds, `setSetting`'s outcomes, `findLimitProblems`, in temp folders of their own.
- `tests/command_registry_test.cpp`: splitting and joining, `closestNames`, the wire form, name rules, errors as replies, `help`.
- `tests/settings_commands_test.cpp`: each command's replies (set, clamped, refused, start-up, unknown), text as typed, groups ending at a dot, `list`'s kinds, `reset` leaving start-up fields, `save-settings`.
