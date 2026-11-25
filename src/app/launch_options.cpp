#include "app/launch_options.h"

#include "platform/command_pipe.h"

#include <stdexcept>

namespace app {

namespace {

constexpr const char* optionList =
    "Options: --pipe <name>, --set <key=value>, --fake-clock, --hidden, --send <command...>";

// The word after an option, which must be there.
const std::string& valueAfter(const std::vector<std::string>& arguments, std::size_t& index, const char* missing) {
    if (index + 1 >= arguments.size()) {
        throw std::invalid_argument(missing);
    }
    return arguments[++index];
}

} // namespace

LaunchOptions parseLaunchOptions(const std::vector<std::string>& arguments) {
    LaunchOptions options;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string& argument = arguments[index];
        if (argument == "--send") {
            if (index + 1 >= arguments.size()) {
                throw std::invalid_argument("--send needs a command");
            }
            options.send =
                std::vector<std::string>(arguments.begin() + static_cast<std::ptrdiff_t>(index) + 1, arguments.end());
            break;
        }
        if (argument == "--pipe") {
            const std::string& name = valueAfter(arguments, index, "--pipe needs a name");
            if (options.pipe) {
                throw std::invalid_argument("--pipe was given twice");
            }
            if (!platform::isPipeName(name)) {
                throw std::invalid_argument("A pipe's name is 1 to 64 letters, digits and dashes, not \"" + name +
                                            "\"");
            }
            options.pipe = name;
        } else if (argument == "--set") {
            options.settings.push_back(core::parseSetOption(valueAfter(arguments, index, "--set needs key=value")));
        } else if (argument == "--fake-clock") {
            if (options.fakeClock) {
                throw std::invalid_argument("--fake-clock was given twice");
            }
            options.fakeClock = true;
        } else if (argument == "--hidden") {
            if (options.hidden) {
                throw std::invalid_argument("--hidden was given twice");
            }
            options.hidden = true;
        } else {
            throw std::invalid_argument("Unknown option \"" + argument + "\". " + optionList);
        }
    }
    return options;
}

std::vector<core::SettingEntry> launchSettings(const LaunchOptions& options) {
    std::vector<core::SettingEntry> settings = options.settings;
    if (options.pipe) {
        settings.push_back({.key = "commands.pipe", .value = *options.pipe});
    }
    return settings;
}

} // namespace app
