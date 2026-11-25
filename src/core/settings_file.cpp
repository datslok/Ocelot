#include "core/settings_file.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace core {

namespace {

constexpr const char* fileHeader =
    "# Settings changed from their defaults. Delete a line to return that setting to its default.\n";

/*
 * Tracks the key of whatever is being visited: each group adds its key and a dot, so a field's full key is its groups'
 * keys and its own. The kinds of field are handed on with their key.
 */
class KeyedVisitor : public SettingsVisitor {
protected:
    virtual void onNumber(const std::string& key, double& value, const NumberLimits& limits) = 0;
    virtual void onInteger(const std::string& key, std::int64_t& value, const IntegerLimits& limits) = 0;
    virtual void onBool(const std::string& key, bool& value, FieldApplies applies) = 0;
    virtual void onText(const std::string& key, std::string& value, const TextLimits& limits) = 0;
    virtual void onChoice(const std::string& key, int& index, const char* const* names, int count,
                          FieldApplies applies) = 0;

    void visitNumber(const char* label, double& value, const NumberLimits& limits) override {
        onNumber(keyOf(label), value, limits);
    }

    void visitInteger(const char* label, std::int64_t& value, const IntegerLimits& limits) override {
        onInteger(keyOf(label), value, limits);
    }

    void visitBool(const char* label, bool& value, FieldApplies applies) override {
        onBool(keyOf(label), value, applies);
    }

    void visitText(const char* label, std::string& value, const TextLimits& limits) override {
        onText(keyOf(label), value, limits);
    }

    void visitChoice(const char* label, int& index, const char* const* names, int count,
                     FieldApplies applies) override {
        onChoice(keyOf(label), index, names, count, applies);
    }

    void visitGroup(const char* label, const std::function<void()>& contents) override {
        const std::size_t outerLength = prefix.size();
        prefix += settingKey(label);
        prefix += '.';
        contents();
        prefix.resize(outerLength);
    }

private:
    std::string keyOf(const char* label) const {
        return prefix + settingKey(label);
    }

    std::string prefix;
};

// The shortest text that reads back as exactly this number (0.1 is "0.1", not 0.1000000000000000055).
std::string numberText(double value) {
    char buffer[64];
    const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return std::string(buffer, result.ptr);
}

std::string integerText(std::int64_t value) {
    return std::to_string(value);
}

const char* boolText(bool value) {
    return value ? "true" : "false";
}

// The whole text must be the number: "1.5x" is not 1.5. Infinities and NaN are not settings.
std::optional<double> readNumber(const std::string& text) {
    double value = 0;
    const char* end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

// Past the int64 range is no number at all (from_chars reports it), never a wrapped one.
std::optional<std::int64_t> readInteger(const std::string& text) {
    std::int64_t value = 0;
    const char* end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        return std::nullopt;
    }
    return value;
}

// quotedText read back: double quotes around it, inside only the escapes it writes and no bare quote.
std::optional<std::string> readQuoted(const std::string& text) {
    if (text.size() < 2 || text.front() != '"' || text.back() != '"') {
        return std::nullopt;
    }
    std::string value;
    for (std::size_t index = 1; index + 1 < text.size(); ++index) {
        const char character = text[index];
        if (character == '"') {
            return std::nullopt;
        }
        if (character != '\\') {
            value += character;
            continue;
        }
        if (index + 2 >= text.size()) {
            return std::nullopt;
        }
        switch (text[++index]) {
        case '"':
            value += '"';
            break;
        case '\\':
            value += '\\';
            break;
        case 'n':
            value += '\n';
            break;
        case 'r':
            value += '\r';
            break;
        case 't':
            value += '\t';
            break;
        default:
            return std::nullopt;
        }
    }
    return value;
}

std::string namesText(const char* const* names, int count) {
    std::string text;
    for (int candidate = 0; candidate < count; ++candidate) {
        text += candidate == 0 ? "" : ", ";
        text += names[candidate];
    }
    return text;
}

// Records each field's value as the file writes it.
class CapturingVisitor final : public KeyedVisitor {
public:
    std::vector<SettingEntry> entries;

protected:
    void onNumber(const std::string& key, double& value, const NumberLimits&) override {
        entries.push_back({.key = key, .value = numberText(value)});
    }

    void onInteger(const std::string& key, std::int64_t& value, const IntegerLimits&) override {
        entries.push_back({.key = key, .value = integerText(value)});
    }

    void onBool(const std::string& key, bool& value, FieldApplies) override {
        entries.push_back({.key = key, .value = boolText(value)});
    }

    void onText(const std::string& key, std::string& value, const TextLimits&) override {
        entries.push_back({.key = key, .value = quotedText(value)});
    }

    void onChoice(const std::string& key, int& index, const char* const* names, int, FieldApplies) override {
        entries.push_back({.key = key, .value = names[index]});
    }
};

// Sets each field named in the entries, clamped to its hard limits, and warns of everything it could not use.
class ApplyingVisitor final : public KeyedVisitor {
public:
    ApplyingVisitor(const std::vector<SettingEntry>& entries, StartupFields startup) : startup(startup) {
        for (const SettingEntry& entry : entries) {
            values[entry.key] = entry.value;
        }
    }

    std::vector<std::string> warnings;

    // Values skipped as not their field's kind or too long; the other warnings only clamped.
    int refused = 0;

    // Keys no field claimed: settings renamed or removed, a newer build's, or typing mistakes. In the entries' order,
    // so the warnings do not depend on how the map sorts.
    void warnOfUnknownKeys(const std::vector<SettingEntry>& entries) {
        std::set<std::string> warned;
        for (const SettingEntry& entry : entries) {
            if (!used.contains(entry.key) && warned.insert(entry.key).second) {
                warnings.push_back(entry.key + ": no such setting (kept in the file)");
            }
        }
    }

protected:
    void onNumber(const std::string& key, double& value, const NumberLimits& limits) override {
        const std::string* text = find(key, limits.applies);
        if (text == nullptr) {
            return;
        }
        const std::optional<double> read = readNumber(*text);
        if (!read) {
            refuse(key, *text, "a number", numberText(value));
            return;
        }
        value = clamped(key, *read, limits.min, limits.max, numberText);
    }

    void onInteger(const std::string& key, std::int64_t& value, const IntegerLimits& limits) override {
        const std::string* text = find(key, limits.applies);
        if (text == nullptr) {
            return;
        }
        const std::optional<std::int64_t> read = readInteger(*text);
        if (!read) {
            refuse(key, *text, "a whole number", integerText(value));
            return;
        }
        value = clamped(key, *read, limits.min, limits.max, integerText);
    }

    void onBool(const std::string& key, bool& value, FieldApplies applies) override {
        const std::string* text = find(key, applies);
        if (text == nullptr) {
            return;
        }
        if (*text != "true" && *text != "false") {
            refuse(key, *text, "true or false", boolText(value));
            return;
        }
        value = *text == "true";
    }

    // Text past its cap is skipped rather than cut, as a cut could split a character.
    void onText(const std::string& key, std::string& value, const TextLimits& limits) override {
        const std::string* text = find(key, limits.applies);
        if (text == nullptr) {
            return;
        }
        const std::optional<std::string> read = readQuoted(*text);
        if (!read) {
            refuse(key, *text, "text in double quotes", quotedText(value));
            return;
        }
        if (read->size() > limits.maxBytes) {
            warnings.push_back(key + ": longer than its limit of " + std::to_string(limits.maxBytes) + " bytes (kept " +
                               quotedText(value) + ")");
            ++refused;
            return;
        }
        value = *read;
    }

    void onChoice(const std::string& key, int& index, const char* const* names, int count,
                  FieldApplies applies) override {
        const std::string* text = find(key, applies);
        if (text == nullptr) {
            return;
        }
        for (int candidate = 0; candidate < count; ++candidate) {
            if (*text == names[candidate]) {
                index = candidate;
                return;
            }
        }
        refuse(key, *text, "one of " + namesText(names, count), names[index]);
    }

private:
    // The entry's text for a field, or null when there is none or it must be left alone.
    const std::string* find(const std::string& key, FieldApplies applies) {
        const auto found = values.find(key);
        if (found == values.end()) {
            return nullptr;
        }
        used.insert(key);
        if (applies == FieldApplies::AtStartup && startup == StartupFields::Keep) {
            return nullptr;
        }
        return &found->second;
    }

    void refuse(const std::string& key, const std::string& text, const std::string& wanted, const std::string& kept) {
        warnings.push_back(key + ": \"" + text + "\" is not " + wanted + " (kept " + kept + ")");
        ++refused;
    }

    template <typename Number, typename Text>
    Number clamped(const std::string& key, Number value, Number min, Number max, Text text) {
        if (value < min) {
            warnings.push_back(key + ": " + text(value) + " is below its limit, " + text(min) + " used");
            return min;
        }
        if (value > max) {
            warnings.push_back(key + ": " + text(value) + " is above its limit, " + text(max) + " used");
            return max;
        }
        return value;
    }

    StartupFields startup;
    std::map<std::string, std::string> values;
    std::set<std::string> used;
};

// The text with spaces, tabs and carriage returns trimmed from both ends.
std::string_view trimmed(std::string_view text) {
    const std::size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

// "key = value" split at the first "=", both sides trimmed; nothing when either side is empty.
std::optional<SettingEntry> splitEntry(std::string_view line) {
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view key = trimmed(line.substr(0, equals));
    const std::string_view value = trimmed(line.substr(equals + 1));
    if (key.empty() || value.empty()) {
        return std::nullopt;
    }
    return SettingEntry{.key = std::string(key), .value = std::string(value)};
}

std::vector<std::string> joinedWarnings(const std::string& prefix, const std::vector<std::string>& warnings) {
    std::vector<std::string> prefixed;
    for (const std::string& warning : warnings) {
        prefixed.push_back(prefix + warning);
    }
    return prefixed;
}

// An integer limit is missing when it is the int64's own extreme, as a number's is when it is infinite.
bool hasLimit(std::int64_t limit) {
    return limit != std::numeric_limits<std::int64_t>::min() && limit != std::numeric_limits<std::int64_t>::max();
}

bool hasLimit(double limit) {
    return std::isfinite(limit);
}

// "0 to 1", "from 0", "up to 5" or nothing, for limits that may be missing.
template <typename Number, typename Text>
std::string rangeText(Number min, Number max, Text text) {
    if (hasLimit(min) && hasLimit(max)) {
        return " " + text(min) + " to " + text(max);
    }
    if (hasLimit(min)) {
        return " from " + text(min);
    }
    return hasLimit(max) ? " up to " + text(max) : std::string();
}

// A number field's kind: its word, its hard limits, its slider's range when it has its own, and its unit.
template <typename Limits, typename Text>
std::string numberTakes(const char* word, const Limits& limits, Text text) {
    std::string takes = word + rangeText(limits.min, limits.max, text);
    if (limits.sliderMin || limits.sliderMax) {
        takes += " (slider " + text(limits.lowestSliderValue()) + " to " + text(limits.highestSliderValue()) + ")";
    }
    if (limits.unit[0] != '\0') {
        takes += std::string(" ") + limits.unit;
    }
    return takes;
}

// Describes each field: its value, its kind, what it takes and when it applies.
class DescribingVisitor final : public KeyedVisitor {
public:
    std::vector<SettingDescription> descriptions;

protected:
    void onNumber(const std::string& key, double& value, const NumberLimits& limits) override {
        add(key, numberText(value), SettingKind::Number, numberTakes("number", limits, numberText), limits.applies);
    }

    void onInteger(const std::string& key, std::int64_t& value, const IntegerLimits& limits) override {
        add(key, integerText(value), SettingKind::Integer, numberTakes("whole number", limits, integerText),
            limits.applies);
    }

    void onBool(const std::string& key, bool& value, FieldApplies applies) override {
        add(key, boolText(value), SettingKind::Bool, "true or false", applies);
    }

    void onText(const std::string& key, std::string& value, const TextLimits& limits) override {
        add(key, quotedText(value), SettingKind::Text, "text up to " + std::to_string(limits.maxBytes) + " bytes",
            limits.applies);
    }

    void onChoice(const std::string& key, int& index, const char* const* names, int count,
                  FieldApplies applies) override {
        add(key, names[index], SettingKind::Choice, "one of " + namesText(names, count), applies);
    }

private:
    void add(const std::string& key, std::string value, SettingKind kind, std::string takes, FieldApplies applies) {
        descriptions.push_back({.key = key,
                                .value = std::move(value),
                                .kind = kind,
                                .takes = std::move(takes),
                                .atStartup = applies == FieldApplies::AtStartup});
    }
};

// Checks each value against its hard limits, each slider range for being usable, and each text against its cap.
class LimitCheckingVisitor final : public KeyedVisitor {
public:
    std::vector<std::string> problems;

protected:
    void onNumber(const std::string& key, double& value, const NumberLimits& limits) override {
        check(key, value >= limits.min && value <= limits.max, numberText(value), limits);
    }

    void onInteger(const std::string& key, std::int64_t& value, const IntegerLimits& limits) override {
        check(key, value >= limits.min && value <= limits.max, integerText(value), limits);
    }

    void onBool(const std::string&, bool&, FieldApplies) override {}

    void onText(const std::string& key, std::string& value, const TextLimits& limits) override {
        if (value.size() > limits.maxBytes) {
            problems.push_back(key + ": " + quotedText(value) + " is longer than its limit of " +
                               std::to_string(limits.maxBytes) + " bytes");
        }
    }

    void onChoice(const std::string& key, int& index, const char* const*, int count, FieldApplies) override {
        if (index < 0 || index >= count) {
            problems.push_back(key + ": " + std::to_string(index) + " is not one of its choices");
        }
    }

private:
    template <typename Limits>
    void check(const std::string& key, bool inside, const std::string& valueText, const Limits& limits) {
        if (!inside) {
            problems.push_back(key + ": " + valueText + " is outside its limits");
        }
        const auto low = limits.lowestSliderValue();
        const auto high = limits.highestSliderValue();
        if (!hasLimit(low) || !hasLimit(high) || !(low < high) || low < limits.min || high > limits.max) {
            problems.push_back(key + ": its slider range must be finite, ordered and within its limits");
        }
    }
};

} // namespace

std::string quotedText(std::string_view text) {
    std::string quoted = "\"";
    for (const char character : text) {
        switch (character) {
        case '"':
            quoted += "\\\"";
            break;
        case '\\':
            quoted += "\\\\";
            break;
        case '\n':
            quoted += "\\n";
            break;
        case '\r':
            quoted += "\\r";
            break;
        case '\t':
            quoted += "\\t";
            break;
        default:
            quoted += character;
        }
    }
    return quoted + "\"";
}

std::vector<SettingEntry> captureSettings(const SettingsWalk& walk) {
    CapturingVisitor visitor;
    walk(visitor);
    return visitor.entries;
}

std::vector<std::string> applySettings(const std::vector<SettingEntry>& entries, const SettingsWalk& walk,
                                       StartupFields startup) {
    ApplyingVisitor visitor(entries, startup);
    walk(visitor);
    visitor.warnOfUnknownKeys(entries);
    return visitor.warnings;
}

std::vector<SettingEntry> unknownEntries(const std::vector<SettingEntry>& entries, const SettingsWalk& walk) {
    std::set<std::string> known;
    for (const SettingEntry& field : captureSettings(walk)) {
        known.insert(field.key);
    }
    std::vector<SettingEntry> unknown;
    for (const SettingEntry& entry : entries) {
        if (!known.contains(entry.key)) {
            unknown.push_back(entry);
        }
    }
    return unknown;
}

/*
 * A value is saved when its text differs from the default's. Comparing text rather than values is exact here, as each
 * value has exactly one text (the shortest that reads back as it).
 */
std::string formatSettingsText(const std::vector<SettingEntry>& current, const std::vector<SettingEntry>& defaults,
                               const std::vector<SettingEntry>& kept) {
    std::map<std::string, std::string> defaultValues;
    for (const SettingEntry& entry : defaults) {
        defaultValues[entry.key] = entry.value;
    }
    std::string text = fileHeader;
    for (const SettingEntry& entry : current) {
        const auto found = defaultValues.find(entry.key);
        if (found == defaultValues.end() || found->second != entry.value) {
            text += entry.key + " = " + entry.value + "\n";
        }
    }
    for (const SettingEntry& entry : kept) {
        text += entry.key + " = " + entry.value + "\n";
    }
    return text;
}

ParsedSettings parseSettingsText(std::string_view text) {
    ParsedSettings parsed;
    int lineNumber = 0;
    std::size_t lineStart = 0;
    while (lineStart < text.size()) {
        std::size_t lineEnd = text.find('\n', lineStart);
        if (lineEnd == std::string_view::npos) {
            lineEnd = text.size();
        }
        ++lineNumber;
        const std::string_view line = trimmed(text.substr(lineStart, lineEnd - lineStart));
        lineStart = lineEnd + 1;
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const std::optional<SettingEntry> entry = splitEntry(line);
        if (!entry) {
            parsed.warnings.push_back("line " + std::to_string(lineNumber) + ": expected \"key = value\", got \"" +
                                      std::string(line) + "\"");
            continue;
        }
        parsed.entries.push_back(*entry);
    }
    return parsed;
}

SettingEntry parseSetOption(std::string_view option) {
    const std::optional<SettingEntry> entry = splitEntry(option);
    if (!entry) {
        throw std::invalid_argument("--set wants key=value, got \"" + std::string(option) + "\"");
    }
    return *entry;
}

std::vector<SettingDescription> describeSettings(const SettingsWalk& walk) {
    DescribingVisitor visitor;
    walk(visitor);
    return visitor.descriptions;
}

std::vector<SettingEntry> quoteTextValues(const std::vector<SettingEntry>& entries, const SettingsWalk& walk) {
    std::set<std::string> textKeys;
    for (const SettingDescription& field : describeSettings(walk)) {
        if (field.kind == SettingKind::Text) {
            textKeys.insert(field.key);
        }
    }
    std::vector<SettingEntry> quoted = entries;
    for (SettingEntry& entry : quoted) {
        if (textKeys.contains(entry.key)) {
            entry.value = quotedText(entry.value);
        }
    }
    return quoted;
}

/*
 * The field is looked up first, so an unknown key and a start-up field are told apart from a bad value; then the
 * value goes through the same visitor the file loads with, so a command and the file read values alike.
 */
SettingChange setSetting(const SettingsWalk& walk, const std::string& key, const std::string& value) {
    const std::vector<SettingDescription> fields = describeSettings(walk);
    const auto field =
        std::find_if(fields.begin(), fields.end(), [&](const SettingDescription& each) { return each.key == key; });
    if (field == fields.end()) {
        return {.outcome = SettingOutcome::Unknown, .value = {}, .message = key + ": no such setting"};
    }
    if (field->atStartup) {
        return {.outcome = SettingOutcome::AtStartupOnly,
                .value = field->value,
                .message = key + " is read only at start-up"};
    }
    const std::string text = field->kind == SettingKind::Text ? quotedText(value) : value;
    ApplyingVisitor visitor({{.key = key, .value = text}}, StartupFields::Keep);
    walk(visitor);
    const std::vector<SettingEntry> after = captureSettings(walk);
    const auto changed =
        std::find_if(after.begin(), after.end(), [&](const SettingEntry& entry) { return entry.key == key; });
    const std::string now = changed == after.end() ? std::string() : changed->value;
    if (visitor.warnings.empty()) {
        return {.outcome = SettingOutcome::Set, .value = now, .message = {}};
    }
    return {.outcome = visitor.refused > 0 ? SettingOutcome::Refused : SettingOutcome::Clamped,
            .value = now,
            .message = visitor.warnings.front()};
}

std::vector<std::string> findLimitProblems(const SettingsWalk& walk) {
    LimitCheckingVisitor visitor;
    walk(visitor);
    return visitor.problems;
}

SavedSettings::SavedSettings(std::filesystem::path path, SettingsWalk walk)
    : path(std::move(path)), walk(std::move(walk)) {}

std::vector<std::string> SavedSettings::load(const std::vector<SettingEntry>& setOptions) {
    defaultValues = captureSettings(walk);
    std::vector<std::string> warnings;
    if (const std::optional<std::string> text = readTextFile(path)) {
        const std::string name = path.filename().string();
        const ParsedSettings parsed = parseSettingsText(*text);
        warnings = joinedWarnings(name + " ", parsed.warnings);
        const std::vector<std::string> applied = applySettings(parsed.entries, walk, StartupFields::Apply);
        const std::vector<std::string> prefixed = joinedWarnings(name + ": ", applied);
        warnings.insert(warnings.end(), prefixed.begin(), prefixed.end());
    }
    const std::vector<SettingEntry> afterFile = captureSettings(walk);
    const std::vector<std::string> setWarnings =
        applySettings(quoteTextValues(setOptions, walk), walk, StartupFields::Apply);
    if (!setWarnings.empty()) {
        throw std::invalid_argument("--set " + setWarnings.front());
    }
    // Both captures walk the same fields in the same order, so entries pair by index.
    const std::vector<SettingEntry> afterLaunch = captureSettings(walk);
    launchChanges.clear();
    for (std::size_t index = 0; index < afterFile.size() && index < afterLaunch.size(); ++index) {
        if (afterFile[index].value != afterLaunch[index].value) {
            launchChanges.push_back({.key = afterFile[index].key,
                                     .fileValue = afterFile[index].value,
                                     .launchValue = afterLaunch[index].value});
        }
    }
    return warnings;
}

void SavedSettings::save() const {
    std::vector<SettingEntry> kept;
    if (const std::optional<std::string> text = readTextFile(path)) {
        kept = unknownEntries(parseSettingsText(*text).entries, walk);
    }
    std::vector<SettingEntry> current = captureSettings(walk);
    for (SettingEntry& entry : current) {
        for (const LaunchChange& change : launchChanges) {
            if (entry.key == change.key && entry.value == change.launchValue) {
                entry.value = change.fileValue;
            }
        }
    }
    writeTextFileAtomically(path, formatSettingsText(current, defaultValues, kept));
}

std::optional<std::string> readTextFile(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    std::ostringstream contents;
    contents << file.rdbuf();
    if (!file) {
        throw std::runtime_error("Could not read " + path.string());
    }
    return contents.str();
}

void writeTextFileAtomically(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error("Could not write " + temporary.string());
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error("Could not replace " + path.string() + ": " + error.message());
    }
}

} // namespace core
