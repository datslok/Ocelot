#include "core/clock.h"

#include <stdexcept>
#include <string>

namespace core {

using std::chrono::duration_cast;
using std::chrono::microseconds;
using std::chrono::milliseconds;

RealClock::RealClock() : start(std::chrono::steady_clock::now()) {}

microseconds RealClock::monotonicNow() const {
    return duration_cast<microseconds>(std::chrono::steady_clock::now() - start);
}

milliseconds RealClock::wallNow() const {
    return duration_cast<milliseconds>(std::chrono::system_clock::now().time_since_epoch());
}

FakeClock::FakeClock(milliseconds startDate) : startDate(startDate) {}

microseconds FakeClock::monotonicNow() const {
    return microseconds{elapsedMicroseconds.load()};
}

milliseconds FakeClock::wallNow() const {
    return startDate + duration_cast<milliseconds>(monotonicNow());
}

void FakeClock::advance(microseconds by) {
    if (by < microseconds{0}) {
        throw std::invalid_argument("A clock never goes back: advance by " + std::to_string(by.count()) + " us");
    }
    elapsedMicroseconds += by.count();
}

} // namespace core
