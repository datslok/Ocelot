#include "app/browser_settings.h"
#include "app/headless.h"
#include "app/launch_options.h"
#include "app/page_file.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "app/screenshot_command.h"
#include "app/scroll_commands.h"
#include "app/shortcuts.h"
#include "app/system_font_files.h"
#include "app/view_source_command.h"
#include "app/wheel_scroll.h"
#include "core/clock.h"
#include "core/clock_commands.h"
#include "core/command_registry.h"
#include "core/settings_commands.h"
#include "core/settings_file.h"
#include "dom/document.h"
#include "paint/raster.h"
#include "platform/command_pipe.h"
#include "platform/input.h"
#include "platform/wheel_setting.h"
#include "platform/window.h"

#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

// The file settings load from and save to, in the working folder for now (docs/architecture/settings-and-commands.md).
constexpr const char* settingsPath = "settings.cfg";

void printTo(std::FILE* stream, const std::string& text) {
    std::fwrite(text.data(), 1, text.size(), stream);
    std::fputc('\n', stream);
    // At once, so a script reading a hidden copy's output sees each line as it is printed.
    std::fflush(stream);
}

// The command line an input event runs: a shortcut's, or for the wheel a scroll-by its distance (app/wheel_scroll.h,
// the system's wheel setting read now, as Chromium reads it); none for the rest.
std::string commandFor(const platform::InputEvent& event, app::WheelScroll& wheel, const app::ScrollSettings& settings,
                       int windowWidth, int windowHeight) {
    if (const auto* key = std::get_if<platform::KeyEvent>(&event)) {
        return std::string(app::shortcutCommand(*key));
    }
    if (const auto* turn = std::get_if<platform::WheelEvent>(&event)) {
        const paint::PageOrigin distance =
            wheel.distance(*turn, platform::systemWheelSetting(), windowWidth, windowHeight, settings);
        if (distance != paint::PageOrigin{}) {
            return "scroll-by " + std::to_string(distance.x) + " " + std::to_string(distance.y);
        }
    }
    return {};
}

// Shortcuts and the wheel run their commands, what went wrong to standard error; pages see no input until phase 7.
// window.printInput shows what arrives.
void handleInput(const std::vector<platform::InputEvent>& events, const app::BrowserSettings& settings,
                 app::WheelScroll& wheel, int windowWidth, int windowHeight, const core::CommandRegistry& registry) {
    for (const platform::InputEvent& event : events) {
        if (settings.window.printInput) {
            printTo(stdout, platform::describe(event));
        }
        const std::string command = commandFor(event, wheel, settings.scroll, windowWidth, windowHeight);
        if (command.empty()) {
            continue;
        }
        if (const core::CommandReply reply = registry.execute(command); !reply.ok) {
            printTo(stderr, reply.text);
        }
    }
}

// --send: one command to a running browser; its reply printed, errors to standard error.
int sendAndPrint(const std::string& pipe, const std::vector<std::string>& words) {
    const core::CommandReply reply = core::decodeReply(platform::sendCommand(pipe, core::joinCommandWords(words)));
    printTo(reply.ok ? stdout : stderr, reply.text);
    return reply.ok ? 0 : 1;
}

// --headless: the page dumped with no window; what went wrong to standard error.
int dumpAndReport(const app::HeadlessRun& run, const app::BrowserSettings& settings) {
    if (const std::optional<std::string> error = app::dumpPage(run, settings)) {
        printTo(stderr, *error);
        return 1;
    }
    return 0;
}

// The page to show, read and parsed; none without one, or when it cannot be read, said on standard error.
std::unique_ptr<dom::Document> openPage(const std::optional<std::string>& path, const html::HtmlSettings& settings) {
    if (!path) {
        return nullptr;
    }
    auto document = std::make_unique<dom::Document>();
    if (const std::optional<std::string> error = app::readPage(*path, settings, *document)) {
        printTo(stderr, *error);
        return nullptr;
    }
    return document;
}

// A running browser: a window showing the page given, or its colour scheme's canvas, and the command pipe, until the
// window closes or quit. The clock is the real one, or with --fake-clock one standing still until advanced
// (docs/architecture/clock.md).
int runBrowser(const app::BrowserSettings& settings, core::SavedSettings& saved, const app::LaunchOptions& options) {
    core::RealClock realClock;
    core::FakeClock fake;
    const core::Clock& clock = options.fakeClock ? static_cast<const core::Clock&>(fake) : realClock;
    core::CommandRegistry registry;
    core::addSettingsCommands(registry, saved);
    core::addClockCommands(registry, clock, options.fakeClock ? &fake : nullptr);
    bool quitting = false;
    registry.add("quit", "quit", "Closes the browser once this reply is sent.",
                 [&quitting](const core::CommandArguments& arguments) {
                     if (!arguments.empty()) {
                         return core::commandError("quit takes nothing");
                     }
                     quitting = true;
                     return core::commandOk("Quitting");
                 });
    // The window first: the pipe's thread wakes it, so the pipe must close before the window does.
    platform::Window window({.title = "Ocelot",
                             .width = settings.window.width,
                             .height = settings.window.height,
                             .hidden = options.hidden});
    app::SystemFontFiles fontFiles;
    app::PageView page(openPage(options.page, settings.html), settings.style, settings.appearance.colorScheme,
                       fontFiles, settings.text);
    app::Picture picture(window, settings.appearance, page);
    window.setRepaint([&picture] { picture.showWhole(); });
    picture.showWhole();
    app::addScreenshotCommand(registry, picture);
    app::addViewSourceCommand(registry, picture, options.page, settings.html);
    app::addScrollCommands(registry, picture, settings.scroll);
    app::WheelScroll wheel;
    std::optional<platform::CommandPipeServer> server;
    if (settings.commands.enabled) {
        server.emplace(settings.commands.name, [&window] { window.wake(); });
        printTo(stdout, "Ocelot is listening on the pipe \"" + settings.commands.name + "\". ocelot.exe --pipe " +
                            settings.commands.name + " --send help lists its commands.");
    }
    while (!quitting) {
        for (const platform::WindowEvent event : window.waitForEvents()) {
            if (event == platform::WindowEvent::closeRequested) {
                quitting = true;
            } else if (event == platform::WindowEvent::repaintNeeded) {
                picture.showWhole();
            } else if (event == platform::WindowEvent::input) {
                handleInput(window.takeInput(), settings, wheel, window.width(), window.height(), registry);
            }
        }
        if (server) {
            for (const platform::CommandRequest& request : server->take()) {
                server->reply(request.id, core::encodeReply(registry.execute(request.line)));
            }
        }
        // A command may have changed what is shown (appearance.colorScheme, view-source, scrolling).
        picture.showChanges();
    }
    return 0;
}

} // namespace

// Exit codes: 0 done, 1 a command, the pipe or a headless dump failed, 2 the options or settings were wrong.
int main(int argc, char** argv) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);
    app::LaunchOptions options;
    app::BrowserSettings settings;
    core::SavedSettings saved(settingsPath, app::walkOf(settings));
    try {
        options = app::parseLaunchOptions(arguments);
        for (const std::string& warning : saved.load(app::launchSettings(options))) {
            printTo(stderr, warning);
        }
    } catch (const std::exception& error) {
        printTo(stderr, error.what());
        return 2;
    }
    try {
        if (options.send) {
            return sendAndPrint(settings.commands.name, *options.send);
        }
        if (options.headless) {
            return dumpAndReport(*options.headless, settings);
        }
        return runBrowser(settings, saved, options);
    } catch (const std::exception& error) {
        printTo(stderr, error.what());
        return 1;
    }
}
