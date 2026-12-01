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

namespace {

// USB HID usages on page 0x07 (https://usb.org/sites/default/files/hut1_5.pdf, chapter 10).
constexpr std::uint16_t space = 0x2C;
constexpr std::uint16_t home = 0x4A;
constexpr std::uint16_t pageUp = 0x4B;
constexpr std::uint16_t end = 0x4D;
constexpr std::uint16_t pageDown = 0x4E;
constexpr std::uint16_t right = 0x4F;
constexpr std::uint16_t left = 0x50;
constexpr std::uint16_t down = 0x51;
constexpr std::uint16_t up = 0x52;

// What pressing the key with the modifiers runs; a repeat when held.
std::string_view pressed(std::uint16_t physicalKey, platform::Modifiers modifiers = {}, bool repeat = false) {
    const char32_t character = physicalKey == space ? U' ' : 0;
    return app::shortcutCommand(
        {.down = true, .physicalKey = physicalKey, .character = character, .modifiers = modifiers, .repeat = repeat});
}

} // namespace

// Chromium's scrolling keys on Windows (MapKeyCodeForScroll, DefaultSpaceEventHandler; docs/research/SCROLLING.md).
TEST(arrowsScrollALine) {
    CHECK_EQUAL(pressed(up), std::string_view("scroll up line"));
    CHECK_EQUAL(pressed(down), std::string_view("scroll down line"));
    CHECK_EQUAL(pressed(left), std::string_view("scroll left line"));
    CHECK_EQUAL(pressed(right), std::string_view("scroll right line"));
}

TEST(pageKeysAndSpaceScrollAPage) {
    CHECK_EQUAL(pressed(pageUp), std::string_view("scroll up page"));
    CHECK_EQUAL(pressed(pageDown), std::string_view("scroll down page"));
    CHECK_EQUAL(pressed(space), std::string_view("scroll down page"));
    CHECK_EQUAL(pressed(space, {.shift = true}), std::string_view("scroll up page"));
    CHECK_EQUAL(pressed(up, {.alt = true}), std::string_view("scroll up page"));
    CHECK_EQUAL(pressed(down, {.alt = true}), std::string_view("scroll down page"));
}

TEST(homeAndEndGoToTheDocumentsEnds) {
    CHECK_EQUAL(pressed(home), std::string_view("scroll up document"));
    CHECK_EQUAL(pressed(end), std::string_view("scroll down document"));
    CHECK_EQUAL(pressed(home, {.control = true}), std::string_view("scroll up document"));
    CHECK_EQUAL(pressed(end, {.control = true}), std::string_view("scroll down document"));
}

// Shift and Meta cancel the arrows and paging keys; with Ctrl only Home and End scroll; Alt+Left and Alt+Right are
// back and forward, not scrolling; Ctrl, Alt or Meta cancel Space.
TEST(otherModifiersDoNotScroll) {
    for (const std::uint16_t key : {up, down, left, right, pageUp, pageDown}) {
        CHECK_EQUAL(pressed(key, {.shift = true}), std::string_view());
        CHECK_EQUAL(pressed(key, {.control = true}), std::string_view());
        CHECK_EQUAL(pressed(key, {.meta = true}), std::string_view());
    }
    CHECK_EQUAL(pressed(left, {.alt = true}), std::string_view());
    CHECK_EQUAL(pressed(right, {.alt = true}), std::string_view());
    CHECK_EQUAL(pressed(home, {.shift = true}), std::string_view());
    for (const platform::Modifiers modifiers :
         {platform::Modifiers{.control = true}, platform::Modifiers{.alt = true}, platform::Modifiers{.meta = true}}) {
        CHECK_EQUAL(pressed(space, modifiers), std::string_view());
    }
}

// Held down, scrolling keeps going, as in Chromium; letting go scrolls nothing.
TEST(scrollingKeysRepeat) {
    CHECK_EQUAL(pressed(down, {}, true), std::string_view("scroll down line"));
    CHECK_EQUAL(pressed(space, {}, true), std::string_view("scroll down page"));
    CHECK_EQUAL(app::shortcutCommand({.down = false, .physicalKey = down}), std::string_view());
}

// Matched by the key's place: a layout putting a letter there (none does on these keys) changes nothing, and a
// letter's key with no character does not count as one.
TEST(scrollingKeysAreMatchedByTheirPlace) {
    CHECK_EQUAL(app::shortcutCommand({.down = true, .physicalKey = down, .character = U'x'}),
                std::string_view("scroll down line"));
    CHECK_EQUAL(app::shortcutCommand({.down = true, .physicalKey = 0x2D, .character = U' '}), std::string_view());
}
