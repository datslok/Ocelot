#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace platform {

/*
 * Input as the engine sees it, without SDL (docs/research/WINDOW.md, "Input"). Positions are in the window's pixels,
 * which on Windows are the screen's own. The DOM's events (KeyboardEvent's code and key, WheelEvent in pixels) are
 * made from these in phase 7.
 */

struct Modifiers {
    bool shift = false;
    bool control = false;
    bool alt = false;
    // The Windows key, the DOM's metaKey.
    bool meta = false;

    bool operator==(const Modifiers&) const = default;
};

struct KeyEvent {
    bool down = true;
    // The key's place on the keyboard as a USB HID usage on page 0x07 (0x04 is A on a US layout), whatever the
    // layout: the same numbering KeyboardEvent.code's names come from. SDL's scancodes are these numbers.
    std::uint16_t physicalKey = 0;
    // The character the layout puts on the key, unshifted; 0 for keys without one (arrows, F1).
    char32_t character = 0;
    Modifiers modifiers{};
    // Held down long enough to repeat.
    bool repeat = false;

    bool operator==(const KeyEvent&) const = default;
};

// Text typed, in UTF-8: after the layout, Shift, dead keys and the IME have done their work.
struct TextEvent {
    std::string text;

    bool operator==(const TextEvent&) const = default;
};

struct PointerMoveEvent {
    float x = 0;
    float y = 0;

    bool operator==(const PointerMoveEvent&) const = default;
};

// The DOM's button order (MouseEvent.button): left 0, middle 1, right 2, back 3, forward 4.
enum class PointerButton { left, middle, right, back, forward };

struct PointerButtonEvent {
    bool down = true;
    PointerButton button = PointerButton::left;
    float x = 0;
    float y = 0;
    // 2 for the second click of a double click, and so on.
    int clicks = 1;

    bool operator==(const PointerButtonEvent&) const = default;
};

// In notches of the wheel: 1 per click of a mouse wheel, fractions from a touchpad. y is positive away from the
// user (scrolling up), x positive to the right, whatever the system's natural-scrolling setting. The modifiers held as
// it turned: Shift turns the wheel sideways (app/wheel_scroll.h).
struct WheelEvent {
    float x = 0;
    float y = 0;
    float pointerX = 0;
    float pointerY = 0;
    Modifiers modifiers{};

    bool operator==(const WheelEvent&) const = default;
};

using InputEvent = std::variant<KeyEvent, TextEvent, PointerMoveEvent, PointerButtonEvent, WheelEvent>;

// One line for the input printout (window.printInput) and tests: "key down 0x04 'a' shift".
std::string describe(const InputEvent& event);

} // namespace platform
