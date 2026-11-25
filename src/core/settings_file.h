#pragma once

#include "core/settings_visitor.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace core {

/*
 * Saving and loading settings as text, one "key = value" line per field, through the same visit() functions everything
 * else walks. Only values that differ from the defaults are saved, so a default improved later still reaches anyone who
 * never changed it, and deleting a line returns that setting to its default.
 *
 * Loading is forgiving, as the file is edited by hand and outlives renamed settings: a value past its limits is clamped
 * and one that does not read as its kind is skipped, each with a warning. A key no field claims is warned of and kept,
 * so a line a newer build wrote survives an older build's save (Chromium does the same; docs/research/
 * SETTINGS_COMMANDS.md).
 */

// One field's full key (its groups' keys and its own, joined with dots) and its value as the file writes it: numbers
// as the shortest text that reads back exactly, bools as true or false, choices by name, text in double quotes.
struct SettingEntry {
    std::string key;
    std::string value;
};

// Every field a walk visits, in visiting order.
std::vector<SettingEntry> captureSettings(const SettingsWalk& walk);

// Start-up fields were read once already while the browser runs; resetting to defaults then leaves them alone.
enum class StartupFields { Apply, Keep };

// Sets the walked fields named in entries; a later entry for the same key wins. Returns a warning for each value
// clamped or skipped and each key no field claims.
std::vector<std::string> applySettings(const std::vector<SettingEntry>& entries, const SettingsWalk& walk,
                                       StartupFields startup);

// The entries no field of the walk claims, in their order: kept, so saving writes them back.
std::vector<SettingEntry> unknownEntries(const std::vector<SettingEntry>& entries, const SettingsWalk& walk);

// The file's text: a comment explaining it, each current value whose text differs from its default, then the kept
// entries as they are.
std::string formatSettingsText(const std::vector<SettingEntry>& current, const std::vector<SettingEntry>& defaults,
                               const std::vector<SettingEntry>& kept);

struct ParsedSettings {
    std::vector<SettingEntry> entries;
    std::vector<std::string> warnings; // one per line that is not "key = value", with its line number
};

// Lines of "key = value", split at the first "="; blank lines and lines starting with # are skipped. Accepts \n and
// \r\n line ends.
ParsedSettings parseSettingsText(std::string_view text);

// A --set option's "key=value", both sides trimmed. Throws std::invalid_argument when either side is empty.
SettingEntry parseSetOption(std::string_view option);

// A text value in the file's form: double quotes around it, with \" \\ \n \r \t escaped.
std::string quotedText(std::string_view text);

enum class SettingKind { Number, Integer, Bool, Choice, Text };

/*
 * One field described for people and for commands: its key and value as the file saves them, its kind, what it takes
 * ("number 0.25 to 5", "whole number 1 to 100", "true or false", "one of Light, Dark", "text up to 2048 bytes"), and
 * whether it is read only at start-up.
 */
struct SettingDescription {
    std::string key;
    std::string value;
    SettingKind kind = SettingKind::Number;
    std::string takes;
    bool atStartup = false;
};

// Every field a walk visits, in visiting order (the order captureSettings gives).
std::vector<SettingDescription> describeSettings(const SettingsWalk& walk);

// Values as people type them (--set home=https://a.org, set home "a b") in the file's form: text fields' values
// quoted, the rest as they are. Keys no field claims are left as they are.
std::vector<SettingEntry> quoteTextValues(const std::vector<SettingEntry>& entries, const SettingsWalk& walk);

// What setting one field live did (setSetting).
enum class SettingOutcome {
    Set,
    Clamped,      // past its hard limits: set to the nearest limit
    Refused,      // not a value of its kind: left as it was
    Unknown,      // no field has the key (a group's name is not a field)
    AtStartupOnly // read once at start-up, so changing it now would do nothing: left as it was
};

struct SettingChange {
    SettingOutcome outcome = SettingOutcome::Set;
    std::string value;   // the field's value afterwards, as the file writes it (empty when Unknown)
    std::string message; // why, unless Set
};

// Sets one field of a running browser by its full key, the value as people type it, as the file would set it, but
// saying exactly what happened.
SettingChange setSetting(const SettingsWalk& walk, const std::string& key, const std::string& value);

// Every field whose value is outside its hard limits, whose slider range is not finite, ordered and inside them, or
// whose text is past its cap: for the tests of every default.
std::vector<std::string> findLimitProblems(const SettingsWalk& walk);

/*
 * The settings file of one running browser: the defaults captured before anything is loaded, so saving can tell what
 * changed. Loading layers the file, then --set, over the defaults, as every browser does with its command line.
 */
class SavedSettings {
public:
    SavedSettings(std::filesystem::path path, SettingsWalk walk);

    // Captures the defaults, applies the file (start-up fields too) and then the --set entries, their text as typed
    // (quoteTextValues). Returns the file's warnings, which are never fatal. Throws std::invalid_argument for a --set
    // entry not used exactly as given (whoever typed it is there), std::runtime_error when the file cannot be read.
    std::vector<std::string> load(const std::vector<SettingEntry>& setOptions);

    // Writes the changed values, and the unknown lines of the file as it is now, so nothing another copy saved
    // meanwhile is lost. What the launch options gave belongs to that launch, as Chromium's command line layer: the
    // file's value is written for it, unless the setting was changed again since. Throws std::runtime_error when it
    // cannot.
    void save() const;

    const std::vector<SettingEntry>& defaults() const {
        return defaultValues;
    }

    const SettingsWalk& settings() const {
        return walk;
    }

    const std::filesystem::path& file() const {
        return path;
    }

private:
    // A setting the launch options changed: its value after the file, and after the launch options.
    struct LaunchChange {
        std::string key;
        std::string fileValue;
        std::string launchValue;
    };

    std::filesystem::path path;
    SettingsWalk walk;
    std::vector<SettingEntry> defaultValues;
    std::vector<LaunchChange> launchChanges;
};

// The whole file, or nothing when it does not exist. Throws std::runtime_error when it exists but cannot be read.
std::optional<std::string> readTextFile(const std::filesystem::path& path);

// Writes a temp file next to the path, then renames it over the path, so a crash leaves the old file or the new,
// never half of one (Chromium's ImportantFileWriter). Throws std::runtime_error when it cannot.
void writeTextFileAtomically(const std::filesystem::path& path, std::string_view text);

} // namespace core
