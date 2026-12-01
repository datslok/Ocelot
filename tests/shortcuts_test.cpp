#include "test.h"

#include "app/shortcuts.h"
#include "platform/input.h"

#include <cstdint>
#include <string_view>

// Keys to commands, matched by the letter the layout puts on the key, as Firefox (docs/research/VIEW_SOURCE.md, "The
// shortcut"). Physical keys are USB HID usages: 0x18 is where U sits on a US keyboard, 0x09 where Dvorak puts it.

namespace {

constexpr std::uint16_t usKeyU = 0x18;
constexpr std::uint16_t dvorakKeyU = 0x09;

platform::KeyEvent controlKey(std::uint16_t physicalKey, char32_t character) {
    return {.down = true, .physicalKey = physicalKey, .character = character, .modifiers = {.control = true}};
}

} // namespace

TEST(controlUViewsTheSource) {
    CHECK_EQUAL(app::shortcutCommand(controlKey(usKeyU, U'u')), std::string_view("view-source"));
}

// Dvorak's U is on the key a US keyboard calls F, and its G on the US U key.
TEST(shortcutsMatchTheLetterNotTheKeysPlace) {
    CHECK_EQUAL(app::shortcutCommand(controlKey(dvorakKeyU, U'u')), std::string_view("view-source"));
    CHECK_EQUAL(app::shortcutCommand(controlKey(usKeyU, U'g')), std::string_view());
}

// Caps Lock may give the capital; the letter is the same.
TEST(shortcutsIgnoreTheLettersCase) {
    CHECK_EQUAL(app::shortcutCommand(controlKey(usKeyU, U'U')), std::string_view("view-source"));
}

// Exactly the shortcut's modifiers: Ctrl+Shift+U is another shortcut, Ctrl+Alt is AltGr on Windows.
TEST(shortcutsNeedExactlyTheirModifiers) {
    platform::KeyEvent key = controlKey(usKeyU, U'u');
    key.modifiers.shift = true;
    CHECK_EQUAL(app::shortcutCommand(key), std::string_view());
    key.modifiers = {.control = true, .alt = true};
    CHECK_EQUAL(app::shortcutCommand(key), std::string_view());
    key.modifiers = {};
    CHECK_EQUAL(app::shortcutCommand(key), std::string_view());
}

// Held down, it runs once, as Chromium; letting go runs nothing.
TEST(shortcutsRunOnPressOnly) {
    platform::KeyEvent key = controlKey(usKeyU, U'u');
    key.repeat = true;
    CHECK_EQUAL(app::shortcutCommand(key), std::string_view());
    key.repeat = false;
    key.down = false;
    CHECK_EQUAL(app::shortcutCommand(key), std::string_view());
}
