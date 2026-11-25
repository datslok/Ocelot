#include "test.h"

#include "base/pixel_buffer.h"
#include "base/rect.h"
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

// A new window first asks to be painted; tests of waiting take that first.
void takeFirstPaint(platform::Window& window) {
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    CHECK(events.size() == 1 && events.front() == platform::WindowEvent::repaintNeeded);
}

} // namespace

TEST(hiddenWindowHasItsSizeAndIsNotShown) {
    platform::Window window(hiddenWindow());
    CHECK_EQUAL(window.width(), 320);
    CHECK_EQUAL(window.height(), 200);
    CHECK(!window.isShown());
}

// Nothing happening: the wait returns nothing once its time is up.
TEST(waitWithNothingToDoTimesOut) {
    platform::Window window(hiddenWindow());
    takeFirstPaint(window);
    const auto start = std::chrono::steady_clock::now();
    CHECK(window.waitForEvents(50ms).empty());
    CHECK(std::chrono::steady_clock::now() - start >= 50ms);
}

TEST(wakeFromAnotherThreadEndsTheWait) {
    platform::Window window(hiddenWindow());
    takeFirstPaint(window);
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
    takeFirstPaint(window);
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
    takeFirstPaint(window);
    window.requestClose();
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    CHECK(events.size() == 1 && events.front() == platform::WindowEvent::closeRequested);
}

TEST(newWindowAsksToBePainted) {
    platform::Window window(hiddenWindow());
    takeFirstPaint(window);
}

TEST(displayScaleIsPositive) {
    platform::Window window(hiddenWindow());
    CHECK(window.displayScale() > 0.0f);
}

// What the window got is what the buffer held, in the damaged rects only.
TEST(presentCopiesOnlyTheGivenRects) {
    platform::Window window(hiddenWindow());
    base::PixelBuffer buffer(320, 200);
    buffer.fill(buffer.bounds(), base::rgb(10, 20, 30));
    window.present(buffer, std::vector{buffer.bounds()});
    buffer.fill(base::Rect{.x = 0, .y = 0, .width = 320, .height = 200}, base::rgb(200, 0, 0));
    window.present(buffer, std::vector{base::Rect{.x = 5, .y = 6, .width = 2, .height = 2}});
    CHECK_EQUAL(window.shownPixel(5, 6), base::rgb(200, 0, 0));
    CHECK_EQUAL(window.shownPixel(6, 7), base::rgb(200, 0, 0));
    CHECK_EQUAL(window.shownPixel(7, 6), base::rgb(10, 20, 30));
    CHECK_EQUAL(window.shownPixel(319, 199), base::rgb(10, 20, 30));
}

// A buffer of another size (a resize the loop has not caught up with) is copied where both overlap, never past.
TEST(presentClipsToTheWindowAndTheBuffer) {
    platform::Window window(hiddenWindow());
    base::PixelBuffer small(10, 10);
    small.fill(small.bounds(), base::rgb(1, 2, 3));
    window.present(small, std::vector{base::Rect{.x = -5, .y = -5, .width = 1000, .height = 1000}});
    CHECK_EQUAL(window.shownPixel(9, 9), base::rgb(1, 2, 3));
    base::PixelBuffer large(1000, 1000);
    large.fill(large.bounds(), base::rgb(4, 5, 6));
    window.present(large, std::vector{large.bounds()});
    CHECK_EQUAL(window.shownPixel(319, 199), base::rgb(4, 5, 6));
}

TEST(resizeAsksForARepaintAndPresentsAtTheNewSize) {
    platform::Window window(hiddenWindow());
    takeFirstPaint(window);
    window.setSize(400, 300);
    const std::vector<platform::WindowEvent> events = window.waitForEvents(10s);
    CHECK(events.size() == 1 && events.front() == platform::WindowEvent::repaintNeeded);
    CHECK_EQUAL(window.width(), 400);
    CHECK_EQUAL(window.height(), 300);
    base::PixelBuffer buffer(400, 300);
    buffer.fill(buffer.bounds(), base::rgb(7, 8, 9));
    window.present(buffer, std::vector{buffer.bounds()});
    CHECK_EQUAL(window.shownPixel(399, 299), base::rgb(7, 8, 9));
}

// Windows asking for the window's pixels (uncovered, grown during a drag) is answered at once, inside its own
// handling, not on the next turn of the loop, so a newly shown area never waits with nothing painted.
TEST(exposeRepaintsAtOnceAndOnlyOnce) {
    platform::Window window(hiddenWindow());
    takeFirstPaint(window);
    int repaints = 0;
    window.setRepaint([&repaints] { ++repaints; });
    window.expose();
    CHECK_EQUAL(repaints, 1);
    CHECK(window.waitForEvents(20ms).empty());
    CHECK_EQUAL(repaints, 1);
}
