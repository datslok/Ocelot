#pragma once

#include "core/settings_file.h"

#include <optional>
#include <string>
#include <vector>

namespace app {

// What --dump writes: the DOM, the box tree or the page's picture.
enum class DumpKind { dom, layout, png };

// --headless <page> with --dump <kind> <out>: a page read and dumped with no window (app/headless.h).
struct HeadlessRun {
    std::string page;
    DumpKind dump;
    std::string out;
};

/*
 * What ocelot.exe was started with:
 *   <file>               a saved page to show in the window; a word not starting with --; view-source:<file> shows
 *                        its text (also with --headless)
 *   --pipe <name>        the command pipe to listen on, or to send to (commands.pipe)
 *   --set <key=value>    a setting over settings.cfg, as typed; given any number of times
 *   --fake-clock         time stands still until the advance command moves it (tests, docs/architecture/clock.md);
 *                        an option, never a setting, so a saved file can never fake someone's clock
 *   --hidden             the window is never shown (Claude's copies, docs/architecture/window.md); an option, never
 *                        a setting, so a saved file can never hide someone's browser
 *   --headless <file>    with --dump dom <out>: the page's DOM written to out in html5lib's tree format, no window
 *   --dump dom <out>     (docs/research/HEADLESS_DOM.md), or with --dump layout <out> its box tree
 *   --dump layout <out>  (docs/research/FIRST_LAYOUT.md), or with --dump png <out> its picture as a PNG
 *   --dump png <out>     (docs/research/REFTESTS.md); neither without the other, nor with --pipe, --hidden, --send
 *   --send <command...>  every later word is one command for a running browser; prints its reply and exits
 * Any order before --send, each once except --set; a page not with --headless, which names its own, nor --send.
 */
struct LaunchOptions {
    std::optional<std::string> page;
    std::optional<std::string> pipe;
    std::vector<core::SettingEntry> settings;
    bool fakeClock = false;
    bool hidden = false;
    std::optional<HeadlessRun> headless;
    std::optional<std::vector<std::string>> send;
};

// Throws std::invalid_argument naming what was wrong and listing the options.
LaunchOptions parseLaunchOptions(const std::vector<std::string>& arguments);

// The settings the options give, in the order they apply: --set's, then --pipe as commands.pipe, so --pipe wins.
std::vector<core::SettingEntry> launchSettings(const LaunchOptions& options);

} // namespace app
