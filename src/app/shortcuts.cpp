#include "app/shortcuts.h"

#include "base/ascii.h"

#include <array>

namespace app {

namespace {

struct Shortcut {
    // Lower case.
    char32_t letter = 0;
    platform::Modifiers modifiers{};
    std::string_view command;
};

// Chromium's and Firefox's keys on Windows and Linux.
constexpr std::array shortcuts = {
    Shortcut{.letter = U'u', .modifiers = {.control = true}, .command = "view-source"},
};

} // namespace

std::string_view shortcutCommand(const platform::KeyEvent& key) {
    if (!key.down || key.repeat) {
        return {};
    }
    const char32_t letter = base::asciiLower(key.character);
    for (const Shortcut& shortcut : shortcuts) {
        if (shortcut.letter == letter && shortcut.modifiers == key.modifiers) {
            return shortcut.command;
        }
    }
    return {};
}

} // namespace app
