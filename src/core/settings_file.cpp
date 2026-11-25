#include "core/settings_file.h"

#include <charconv>
#include <cmath>
#include <fstream>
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
    const std::vector<std::string> setWarnings = applySettings(setOptions, walk, StartupFields::Apply);
    if (!setWarnings.empty()) {
        throw std::invalid_argument("--set " + setWarnings.front());
    }
    return warnings;
}

void SavedSettings::save() const {
    std::vector<SettingEntry> kept;
    if (const std::optional<std::string> text = readTextFile(path)) {
        kept = unknownEntries(parseSettingsText(*text).entries, walk);
    }
    writeTextFileAtomically(path, formatSettingsText(captureSettings(walk), defaultValues, kept));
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
