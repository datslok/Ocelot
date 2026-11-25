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
- The file is `settings.cfg` in the working folder for now (git-ignored, its `.tmp` too); a profile folder comes through `platform/`. Read once at start-up, written only on a save: nothing while running.

## Tests

- `tests/settings_visitor_test.cpp`: keys, every kind seen and changed in order, groups around their contents, the conversions at their edges (a `uint64_t` past int64 kept, clamps both ways, negatives to 0), slider ranges.
- `tests/settings_file_test.cpp`: each kind captured and applied, shortest numbers, quoting, clamps and skips with their warnings, unknown keys warned of and kept, start-up fields kept, the file's text, parsing and its warnings, a round trip of every kind, `--set` parsing and refusals, the atomic write, loading's layers and saving's kept lines, in temp folders of their own.
