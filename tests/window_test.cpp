#include "test.h"

#include "platform/window.h"

#include <chrono>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

// Hidden, so the suite never puts a window on the user's screen.
platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

} // namespace

TEST(hiddenWindowHasItsSizeAndIsNotShown) {
    platform::Window window(hiddenWindow());
    CHECK_EQUAL(window.width(), 320);
    CHECK_EQUAL(window.height(), 200);
    CHECK(!window.isShown());
}

// Nothing happening: the wait returns nothing once its time is up, whatever SDL said about the new window.
TEST(waitWithNothingToDoTimesOut) {
    platform::Window window(hiddenWindow());
    const auto start = std::chrono::steady_clock::now();
    CHECK(window.waitForEvents(50ms).empty());
    CHECK(std::chrono::steady_clock::now() - start >= 50ms);
}

TEST(wakeFromAnotherThreadEndsTheWait) {
    platform::Window window(hiddenWindow());
    std::thread waker([&window] {
        std::this_thread::sleep_for(20ms);
        window.wake();
    });
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    waker.join();
    CHECK_EQUAL(events.size(), 1u);
    CHECK(!events.empty() && events.front() == platform::WindowEvent::woken);
}

// Wakes before the loop looks are one: the pipe's thread can never flood SDL's queue.
TEST(wakesWaitingAreOne) {
    platform::Window window(hiddenWindow());
    window.wake();
    window.wake();
    window.wake();
    CHECK_EQUAL(window.waitForEvents(10s).size(), 1u);
    CHECK(window.waitForEvents(20ms).empty());
    window.wake();
    CHECK_EQUAL(window.waitForEvents(10s).size(), 1u);
}

TEST(closeRequestEndsTheWait) {
    platform::Window window(hiddenWindow());
    window.requestClose();
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    CHECK(events.size() == 1 && events.front() == platform::WindowEvent::closeRequested);
}
