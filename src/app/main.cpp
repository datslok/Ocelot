#include "app/browser_settings.h"
#include "app/launch_options.h"
#include "core/clock.h"
#include "core/clock_commands.h"
#include "core/command_registry.h"
#include "core/settings_commands.h"
#include "core/settings_file.h"
#include "platform/command_pipe.h"

#include <condition_variable>
#include <cstdio>
#include <exception>
#include <mutex>
#include <string>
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

// The main loop sleeps on this until the pipe's thread signals a line, so a browser waiting uses no CPU.
class Wakeup {
public:
    void signal() {
        {
            std::lock_guard lock(mutex);
            signaled = true;
        }
        woken.notify_one();
    }

    void wait() {
        std::unique_lock lock(mutex);
        woken.wait(lock, [this] { return signaled; });
        signaled = false;
    }

private:
    std::mutex mutex;
    std::condition_variable woken;
    bool signaled = false;
};

// --send: one command to a running browser; its reply printed, errors to standard error.
int sendAndPrint(const std::string& pipe, const std::vector<std::string>& words) {
    const core::CommandReply reply = core::decodeReply(platform::sendCommand(pipe, core::joinCommandWords(words)));
    printTo(reply.ok ? stdout : stderr, reply.text);
    return reply.ok ? 0 : 1;
}

// A running browser. No window yet (phase 0's last step): it listens on its pipe and runs commands until quit.
// The clock is the real one, or with --fake-clock one standing still until advanced (docs/architecture/clock.md).
int runBrowser(const app::BrowserSettings& settings, core::SavedSettings& saved, bool fakeClock) {
    if (!settings.commands.enabled) {
        printTo(stdout, "Ocelot has no window yet and commands.enabled is off, so there is nothing to do.");
        return 0;
    }
    core::RealClock realClock;
    core::FakeClock fake;
    const core::Clock& clock = fakeClock ? static_cast<const core::Clock&>(fake) : realClock;
    core::CommandRegistry registry;
    core::addSettingsCommands(registry, saved);
    core::addClockCommands(registry, clock, fakeClock ? &fake : nullptr);
    bool quitting = false;
    registry.add("quit", "quit", "Closes the browser once this reply is sent.",
                 [&quitting](const core::CommandArguments& arguments) {
                     if (!arguments.empty()) {
                         return core::commandError("quit takes nothing");
                     }
                     quitting = true;
                     return core::commandOk("Quitting");
                 });
    Wakeup wakeup;
    platform::CommandPipeServer server(settings.commands.name, [&wakeup] { wakeup.signal(); });
    printTo(stdout, "Ocelot is listening on the pipe \"" + settings.commands.name + "\". ocelot.exe --pipe " +
                        settings.commands.name + " --send help lists its commands.");
    while (!quitting) {
        wakeup.wait();
        for (const platform::CommandRequest& request : server.take()) {
            server.reply(request.id, core::encodeReply(registry.execute(request.line)));
        }
    }
    return 0;
}

} // namespace

// Exit codes: 0 done, 1 a command or the pipe failed, 2 the options or settings were wrong.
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
        return runBrowser(settings, saved, options.fakeClock);
    } catch (const std::exception& error) {
        printTo(stderr, error.what());
        return 1;
    }
}
