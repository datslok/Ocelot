#include "app/shortcuts.h"

#include "base/ascii.h"

#include <array>
#include <cstdint>

namespace app {

namespace {

// USB HID usages on page 0x07 (platform::KeyEvent::physicalKey) of the keys matched by their place.
constexpr std::uint16_t spaceKey = 0x2C;
constexpr std::uint16_t homeKey = 0x4A;
constexpr std::uint16_t pageUpKey = 0x4B;
constexpr std::uint16_t endKey = 0x4D;
constexpr std::uint16_t pageDownKey = 0x4E;
constexpr std::uint16_t rightKey = 0x4F;
constexpr std::uint16_t leftKey = 0x50;
constexpr std::uint16_t downKey = 0x51;
constexpr std::uint16_t upKey = 0x52;

struct Shortcut {
    // A letter's shortcut, lower case; 0 for a key matched by its place.
    char32_t letter = 0;
    // A key printing nothing (arrows) or the same in every layout (Space), matched by its place.
    std::uint16_t physicalKey = 0;
    platform::Modifiers modifiers{};
    // Held down, it runs again at each repeat: scrolling keeps going, as in Chromium.
    bool repeats = false;
    std::string_view command;
};

constexpr platform::Modifiers none{};
constexpr platform::Modifiers control{.control = true};
constexpr platform::Modifiers shift{.shift = true};
constexpr platform::Modifiers alt{.alt = true};

constexpr Shortcut scrolling(std::uint16_t key, platform::Modifiers modifiers, std::string_view command) {
    return {.physicalKey = key, .modifiers = modifiers, .repeats = true, .command = command};
}

/*
 * Chromium's and Firefox's keys on Windows and Linux. Scrolling as Chromium's MapKeyCodeForScroll and
 * DefaultSpaceEventHandler (docs/research/SCROLLING.md): arrows a line, PageUp, PageDown and Alt+Up, Alt+Down a page,
 * Home and End (with Ctrl too) the document, Space and Shift+Space a page; any other modifiers do not scroll. Space
 * will step aside for a focused text field once pages take input (phase 7).
 */
constexpr std::array shortcuts = {
    Shortcut{.letter = U'u', .modifiers = control, .command = "view-source"},
    scrolling(upKey, none, "scroll up line"),
    scrolling(downKey, none, "scroll down line"),
    scrolling(leftKey, none, "scroll left line"),
    scrolling(rightKey, none, "scroll right line"),
    scrolling(upKey, alt, "scroll up page"),
    scrolling(downKey, alt, "scroll down page"),
    scrolling(pageUpKey, none, "scroll up page"),
    scrolling(pageDownKey, none, "scroll down page"),
    scrolling(spaceKey, none, "scroll down page"),
    scrolling(spaceKey, shift, "scroll up page"),
    scrolling(homeKey, none, "scroll up document"),
    scrolling(homeKey, control, "scroll up document"),
    scrolling(endKey, none, "scroll down document"),
    scrolling(endKey, control, "scroll down document"),
};

bool matches(const Shortcut& shortcut, const platform::KeyEvent& key) {
    if (shortcut.modifiers != key.modifiers || (key.repeat && !shortcut.repeats)) {
        return false;
    }
    if (shortcut.letter != 0) {
        return shortcut.letter == base::asciiLower(key.character);
    }
    return shortcut.physicalKey == key.physicalKey;
}

} // namespace

std::string_view shortcutCommand(const platform::KeyEvent& key) {
    if (!key.down) {
        return {};
    }
    for (const Shortcut& shortcut : shortcuts) {
        if (matches(shortcut, key)) {
            return shortcut.command;
        }
    }
    return {};
}

} // namespace app
