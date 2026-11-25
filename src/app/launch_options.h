#pragma once

#include "core/settings_file.h"

#include <optional>
#include <string>
#include <vector>

namespace app {

/*
 * What ocelot.exe was started with:
 *   --pipe <name>        the command pipe to listen on, or to send to (commands.pipe)
 *   --set <key=value>    a setting over settings.cfg, as typed; given any number of times
 *   --send <command...>  every later word is one command for a running browser; prints its reply and exits
 * Any order before --send, each once except --set.
 */
struct LaunchOptions {
    std::optional<std::string> pipe;
    std::vector<core::SettingEntry> settings;
    std::optional<std::vector<std::string>> send;
};

// Throws std::invalid_argument naming what was wrong and listing the options.
LaunchOptions parseLaunchOptions(const std::vector<std::string>& arguments);

// The settings the options give, in the order they apply: --set's, then --pipe as commands.pipe, so --pipe wins.
std::vector<core::SettingEntry> launchSettings(const LaunchOptions& options);

} // namespace app
