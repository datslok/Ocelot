#include "test.h"

#include "platform/input.h"
#include "platform/window.h"

#include <chrono>
#include <string>
#include <vector>

namespace {

using namespace std::chrono_literals;

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

// Sends one event through SDL as a real one comes, and gives back what the window made of it.
std::vector<platform::InputEvent> roundTrip(const platform::InputEvent& event) {
    platform::Window window(hiddenWindow());
    window.waitForEvents(10s);
    window.simulate(event);
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    CHECK(events.size() == 1 && events.front() == platform::WindowEvent::input);
    return window.takeInput();
}

std::string describeAll(const std::vector<platform::InputEvent>& events) {
    std::string text;
    for (const platform::InputEvent& event : events) {
        text += platform::describe(event) + "\n";
    }
    return text;
}

} // namespace

TEST(inputDescriptions) {
    CHECK_EQUAL(platform::describe(platform::KeyEvent{.down = true,
                                                      .physicalKey = 0x04,
                                                      .character = U'a',
                                                      .modifiers = {.shift = true, .control = true},
                                                      .repeat = true}),
                "key down 0x04 'a' shift control repeat");
    CHECK_EQUAL(platform::describe(platform::KeyEvent{.down = false, .physicalKey = 0x29}), "key up 0x29");
    CHECK_EQUAL(platform::describe(platform::TextEvent{.text = "caf\xC3\xA9"}), "text \"caf\xC3\xA9\"");
    CHECK_EQUAL(platform::describe(platform::PointerMoveEvent{.x = 12.5f, .y = 30}), "pointer move 12.5 30");
    CHECK_EQUAL(platform::describe(platform::PointerButtonEvent{
                    .down = true, .button = platform::PointerButton::right, .x = 1, .y = 2, .clicks = 2}),
                "pointer down right 1 2 clicks 2");
    CHECK_EQUAL(platform::describe(platform::WheelEvent{.x = 0, .y = -1.25f, .pointerX = 5, .pointerY = 6}),
                "wheel 0 -1.25 at 5 6");
    CHECK_EQUAL(platform::describe(platform::WheelEvent{
                    .x = 0, .y = -1, .pointerX = 5, .pointerY = 6, .modifiers = {.shift = true, .meta = true}}),
                "wheel 0 -1 at 5 6 shift meta");
}

TEST(keysComeThroughWithTheirPhysicalKeyAndModifiers) {
    CHECK_EQUAL(describeAll(roundTrip(platform::KeyEvent{
                    .down = true, .physicalKey = 0x04, .character = U'a', .modifiers = {.alt = true}})),
                "key down 0x04 'a' alt\n");
    CHECK_EQUAL(describeAll(roundTrip(platform::KeyEvent{.down = false, .physicalKey = 0xE1})), "key up 0xE1\n");
}

// SDL gives Escape and Enter the codes of control characters; they are named keys, with no character.
TEST(controlKeysHaveNoCharacter) {
    CHECK_EQUAL(describeAll(roundTrip(platform::KeyEvent{.down = true, .physicalKey = 0x29, .character = 0x1B})),
                "key down 0x29\n");
    CHECK_EQUAL(describeAll(roundTrip(platform::KeyEvent{.down = true, .physicalKey = 0x28, .character = U'\r'})),
                "key down 0x28\n");
}

TEST(textComesThroughInUtf8) {
    CHECK_EQUAL(describeAll(roundTrip(platform::TextEvent{.text = "\xE2\x82\xAC!"})), "text \"\xE2\x82\xAC!\"\n");
}

TEST(pointerAndWheelComeThrough) {
    CHECK_EQUAL(describeAll(roundTrip(platform::PointerMoveEvent{.x = 10.5f, .y = 20})), "pointer move 10.5 20\n");
    CHECK_EQUAL(describeAll(roundTrip(platform::PointerButtonEvent{
                    .down = false, .button = platform::PointerButton::back, .x = 3, .y = 4, .clicks = 1})),
                "pointer up back 3 4 clicks 1\n");
    CHECK_EQUAL(describeAll(roundTrip(platform::WheelEvent{.x = 0.5f, .y = 2, .pointerX = 7, .pointerY = 8})),
                "wheel 0.5 2 at 7 8\n");
}

// SDL's wheel event has no modifiers: the window reads the keyboard's as it takes the event.
TEST(wheelComesThroughWithItsModifiers) {
    CHECK_EQUAL(describeAll(roundTrip(platform::WheelEvent{
                    .x = 0, .y = 1, .pointerX = 7, .pointerY = 8, .modifiers = {.shift = true, .control = true}})),
                "wheel 0 1 at 7 8 shift control\n");
    CHECK_EQUAL(describeAll(roundTrip(platform::WheelEvent{.x = 0, .y = 1, .pointerX = 7, .pointerY = 8})),
                "wheel 0 1 at 7 8\n");
}

// Input waits for the loop in order; takeInput hands it over once.
TEST(inputKeepsItsOrderAndIsTakenOnce) {
    platform::Window window(hiddenWindow());
    window.waitForEvents(10s);
    window.simulate(platform::KeyEvent{.down = true, .physicalKey = 0x05, .character = U'b'});
    window.simulate(platform::TextEvent{.text = "b"});
    window.simulate(platform::KeyEvent{.down = false, .physicalKey = 0x05, .character = U'b'});
    window.waitForEvents(10s);
    CHECK_EQUAL(describeAll(window.takeInput()), "key down 0x05 'b'\ntext \"b\"\nkey up 0x05 'b'\n");
    CHECK(window.takeInput().empty());
}
