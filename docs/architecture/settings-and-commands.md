# Settings and commands

Covers: `src/core/settings_visitor`

Every tunable value described once (CLAUDE.md rule 11). Why it is shaped this way, and what shipped browsers do: `docs/research/SETTINGS_COMMANDS.md`.

## The visitor

One `visit(settings, SettingsVisitor&)` per settings struct names each field once; the settings file, the commands and the defaults' tests all walk it, so a new field needs only that line.

- `core::SettingsVisitor` (`core/settings_visitor.h`): public `field`, `choice`, `group`; a visitor implements the protected `visitNumber`, `visitInteger`, `visitBool`, `visitText`, `visitChoice`, `visitGroup`.
- Every other type is converted in the base, once, so visitors see five kinds:

| Field type | Seen as | Note |
|---|---|---|
| `double`, `float` | number (`double`) | a double holds every float exactly, so looking never changes one |
| any integer type | integer (`std::int64_t`) | written back only if changed, clamped to the type's range: a `uint64_t` past the int64 range is not cut by being looked at; a negative for an unsigned type becomes 0 |
| `bool` | itself | |
| `std::string` | text | capped at `TextLimits::maxBytes` (default 1024) |
| enum (`choice`) | index | values 0, 1, 2... matching a `std::array` of names |
| `group` | label and callback | a visitor may skip the contents |

- **Limits** (`NumberLimits`, `IntegerLimits`, `TextLimits`): `min` and `max` are hard (the file clamps to them, the tests check defaults inside them); `sliderMin` and `sliderMax` the useful range, defaulting to the hard limits, so a field without finite hard limits must give them; `unit`; `applies` (`FieldApplies::Live` or `AtStartup`, read once at start-up).
- `SettingsWalk` = `std::function<void(SettingsVisitor&)>`.
- **Keys** (`settingKey`): the label's runs of ASCII letters and digits in lower camel case, the first run lowered whole ("GPU validation" gives `gpuValidation`, "Target FPS" gives `targetFPS`); groups join with dots. ASCII only, so a key never depends on the C locale. Name labels after their members.

## Tests

`tests/settings_visitor_test.cpp`: keys, every kind seen and changed in order, groups around their contents, the conversions at their edges (a float exact, a `uint64_t` past int64 kept, clamps both ways, negatives to 0), slider ranges.
