#include "platform/input.h"

#include "base/utf8.h"

#include <format>

namespace platform {

namespace {

const char* nameOf(PointerButton button) {
    switch (button) {
    case PointerButton::left:
        return "left";
    case PointerButton::middle:
        return "middle";
    case PointerButton::right:
        return "right";
    case PointerButton::back:
        return "back";
    case PointerButton::forward:
        return "forward";
    }
    return "unknown";
}

std::string describeKey(const KeyEvent& key) {
    std::string text = std::format("key {} 0x{:02X}", key.down ? "down" : "up", key.physicalKey);
    if (key.character != 0) {
        text += " '";
        base::appendUtf8(key.character, text);
        text += "'";
    }
    const std::pair<bool, const char*> flags[] = {{key.modifiers.shift, " shift"},
                                                  {key.modifiers.control, " control"},
                                                  {key.modifiers.alt, " alt"},
                                                  {key.modifiers.meta, " meta"},
                                                  {key.repeat, " repeat"}};
    for (const auto& [on, name] : flags) {
        if (on) {
            text += name;
        }
    }
    return text;
}

} // namespace

std::string describe(const InputEvent& event) {
    if (const auto* key = std::get_if<KeyEvent>(&event)) {
        return describeKey(*key);
    }
    if (const auto* text = std::get_if<TextEvent>(&event)) {
        return "text \"" + text->text + "\"";
    }
    if (const auto* move = std::get_if<PointerMoveEvent>(&event)) {
        return std::format("pointer move {} {}", move->x, move->y);
    }
    if (const auto* button = std::get_if<PointerButtonEvent>(&event)) {
        return std::format("pointer {} {} {} {} clicks {}", button->down ? "down" : "up", nameOf(button->button),
                           button->x, button->y, button->clicks);
    }
    const auto& wheel = std::get<WheelEvent>(event);
    return std::format("wheel {} {} at {} {}", wheel.x, wheel.y, wheel.pointerX, wheel.pointerY);
}

} // namespace platform
