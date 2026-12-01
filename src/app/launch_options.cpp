#include "app/launch_options.h"

#include "platform/command_pipe.h"

#include <stdexcept>
#include <utility>

namespace app {

namespace {

// clang-format off: it re-splits this literal on every run.
constexpr const char* optionList =
    "Options: <file>, --pipe <name>, --set <key=value>, --fake-clock, --hidden, --headless <file>, --dump dom|layout|png <out>, "
    "--send <command...>";
// clang-format on

// The word after an option, which must be there.
const std::string& valueAfter(const std::vector<std::string>& arguments, std::size_t& index, const char* missing) {
    if (index + 1 >= arguments.size()) {
        throw std::invalid_argument(missing);
    }
    return arguments[++index];
}

struct DumpRequest {
    DumpKind kind;
    std::string out;
};

// --dump's two words: what to dump, then the file.
DumpRequest dumpAfter(const std::vector<std::string>& arguments, std::size_t& index) {
    if (index + 2 >= arguments.size()) {
        throw std::invalid_argument("--dump needs what to dump and a file");
    }
    const std::string& kind = arguments[index + 1];
    DumpKind dumpKind = DumpKind::dom;
    if (kind == "layout") {
        dumpKind = DumpKind::layout;
    } else if (kind == "png") {
        dumpKind = DumpKind::png;
    } else if (kind != "dom") {
        throw std::invalid_argument("--dump takes dom, layout or png");
    }
    index += 2;
    return {.kind = dumpKind, .out = arguments[index]};
}

// --headless and --dump each need the other, and a run without a window takes none of the window's options.
std::optional<HeadlessRun> headlessRun(const LaunchOptions& options, const std::optional<std::string>& page,
                                       const std::optional<DumpRequest>& dump) {
    if (!page && !dump) {
        return std::nullopt;
    }
    if (!dump) {
        throw std::invalid_argument("--headless needs --dump dom|layout|png <out>");
    }
    if (!page) {
        throw std::invalid_argument("--dump needs --headless <file>");
    }
    if (options.pipe || options.hidden || options.send) {
        throw std::invalid_argument("--headless runs without a window or pipe: not with --pipe, --hidden or --send");
    }
    return HeadlessRun{.page = *page, .dump = dump->kind, .out = dump->out};
}

} // namespace

LaunchOptions parseLaunchOptions(const std::vector<std::string>& arguments) {
    LaunchOptions options;
    std::optional<std::string> page;
    std::optional<DumpRequest> dump;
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
        } else if (argument == "--headless") {
            const std::string& file = valueAfter(arguments, index, "--headless needs a file");
            if (page) {
                throw std::invalid_argument("--headless was given twice");
            }
            page = file;
        } else if (argument == "--dump") {
            DumpRequest request = dumpAfter(arguments, index);
            if (dump) {
                throw std::invalid_argument("--dump was given twice");
            }
            dump = std::move(request);
        } else if (!argument.starts_with("--")) {
            if (options.page) {
                throw std::invalid_argument("A page was given twice: \"" + *options.page + "\" and \"" + argument +
                                            "\"");
            }
            options.page = argument;
        } else {
            throw std::invalid_argument("Unknown option \"" + argument + "\". " + optionList);
        }
    }
    options.headless = headlessRun(options, page, dump);
    if (options.page && (options.headless || options.send)) {
        throw std::invalid_argument(
            "A page is shown in the window: not with --headless, which names its own, or --send");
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
