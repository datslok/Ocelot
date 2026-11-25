#include "core/settings_commands.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace core {

namespace {

// The fields a key names: the field itself, every field in the group it names, or all of them for "all". A group's
// name must end at a dot, so "win" names nothing.
std::vector<SettingDescription> fieldsNamed(const std::vector<SettingDescription>& fields, const std::string& key) {
    if (key == "all") {
        return fields;
    }
    std::vector<SettingDescription> named;
    const std::string group = key + ".";
    for (const SettingDescription& field : fields) {
        if (field.key == key || field.key.starts_with(group)) {
            named.push_back(field);
        }
    }
    return named;
}

// What is said about a key nothing answers to: the nearest keys, and how to see them all.
std::string unknownKeyText(const std::string& key, const std::vector<SettingDescription>& fields) {
    std::vector<std::string> keys;
    for (const SettingDescription& field : fields) {
        keys.push_back(field.key);
    }
    std::string text = "No setting or group called \"" + key + "\".";
    const std::vector<std::string> near = closestNames(key, keys);
    for (std::size_t index = 0; index < near.size(); ++index) {
        text += (index == 0 ? " Did you mean " : ", ") + near[index];
    }
    return text + (near.empty() ? "" : "?") + " \"list\" shows every setting.";
}

// The fields under get's or list's optional key, or all without one; std::invalid_argument when none match.
std::vector<SettingDescription> fieldsToShow(const SettingsWalk& walk, const CommandArguments& arguments,
                                             const char* command) {
    if (arguments.size() > 1) {
        throw std::invalid_argument(std::string(command) + " takes at most one key or group");
    }
    const std::vector<SettingDescription> fields = describeSettings(walk);
    const std::vector<SettingDescription> named = arguments.empty() ? fields : fieldsNamed(fields, arguments.front());
    if (named.empty()) {
        throw std::invalid_argument(unknownKeyText(arguments.front(), fields));
    }
    return named;
}

CommandReply setCommand(const SavedSettings& saved, const CommandArguments& arguments) {
    std::string key;
    std::string value;
    if (arguments.size() == 2) {
        key = arguments[0];
        value = arguments[1];
    } else if (arguments.size() == 1 && arguments[0].find('=') != std::string::npos) {
        const std::size_t equals = arguments[0].find('=');
        key = arguments[0].substr(0, equals);
        value = arguments[0].substr(equals + 1);
    } else {
        return commandError("Usage: set <key> <value>, or set <key>=<value>");
    }
    const SettingChange change = setSetting(saved.settings(), key, value);
    switch (change.outcome) {
    case SettingOutcome::Set:
        return commandOk(key + " = " + change.value);
    case SettingOutcome::Clamped:
        return commandOk(key + " = " + change.value + " (" + change.message + ")");
    case SettingOutcome::Refused:
        return commandError(change.message);
    case SettingOutcome::AtStartupOnly:
        return commandError(key + " is read only at start-up, so changing it now would do nothing. Give it at launch " +
                            "with --set " + key + "=" + value + ", or save it in " + saved.file().filename().string() +
                            ".");
    case SettingOutcome::Unknown:
        break;
    }
    return commandError(unknownKeyText(key, describeSettings(saved.settings())));
}

CommandReply resetCommand(const SavedSettings& saved, const CommandArguments& arguments) {
    if (arguments.size() != 1) {
        return commandError("Usage: reset <key>, reset <group> or reset all");
    }
    const std::vector<SettingDescription> fields = describeSettings(saved.settings());
    const std::vector<SettingDescription> named = fieldsNamed(fields, arguments.front());
    if (named.empty()) {
        return commandError(unknownKeyText(arguments.front(), fields));
    }
    std::vector<SettingEntry> entries;
    for (const SettingDescription& field : named) {
        const auto found = std::find_if(saved.defaults().begin(), saved.defaults().end(),
                                        [&](const SettingEntry& entry) { return entry.key == field.key; });
        if (!field.atStartup && found != saved.defaults().end()) {
            entries.push_back(*found);
        }
    }
    applySettings(entries, saved.settings(), StartupFields::Keep);
    const std::size_t kept = named.size() - entries.size();
    return commandOk("Reset " + std::to_string(entries.size()) + " settings to their defaults" +
                     (kept > 0 ? " (" + std::to_string(kept) + " read only at start-up left as they are)" : ""));
}

} // namespace

void addSettingsCommands(CommandRegistry& registry, SavedSettings& saved) {
    registry.add("set", "set <key> <value>",
                 "Changes a setting live, by its key in settings.cfg (\"list\" shows them), e.g. set window.zoom 1.5.",
                 [&saved](const CommandArguments& arguments) { return setCommand(saved, arguments); });

    registry.add("get", "get [key or group]", "Shows a setting's value, every value in a group, or all of them.",
                 [&saved](const CommandArguments& arguments) {
                     std::string text;
                     for (const SettingDescription& field : fieldsToShow(saved.settings(), arguments, "get")) {
                         text += (text.empty() ? "" : "\n") + field.key + " = " + field.value;
                     }
                     return commandOk(text);
                 });

    registry.add("list", "list [key or group]",
                 "Shows settings with what each takes (its kind, limits and unit) and which are read only at start-up.",
                 [&saved](const CommandArguments& arguments) {
                     std::string text;
                     for (const SettingDescription& field : fieldsToShow(saved.settings(), arguments, "list")) {
                         text += (text.empty() ? "" : "\n") + field.key + " = " + field.value + "    (" + field.takes +
                                 (field.atStartup ? "; read only at start-up" : "") + ")";
                     }
                     return commandOk(text);
                 });

    registry.add("reset", "reset <key, group or all>",
                 "Returns settings to their defaults (not saved until save-settings).",
                 [&saved](const CommandArguments& arguments) { return resetCommand(saved, arguments); });

    registry.add("save-settings", "save-settings", "Saves the settings changed from their defaults to settings.cfg.",
                 [&saved](const CommandArguments& arguments) {
                     if (!arguments.empty()) {
                         return commandError("save-settings takes nothing");
                     }
                     saved.save();
                     return commandOk("Saved to " + saved.file().filename().string());
                 });
}

} // namespace core
