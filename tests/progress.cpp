#include "progress.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

namespace test {

namespace {

// One line of the times file, "0.012 name", into times; a line that is not that is skipped.
void parseTimeLine(std::string_view line, TestTimes& times) {
    std::size_t space = line.find(' ');
    if (space == std::string_view::npos || space + 1 == line.size()) {
        return;
    }
    double seconds = 0.0;
    std::string_view number = line.substr(0, space);
    auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), seconds);
    if (error != std::errc{} || end != number.data() + number.size() || !std::isfinite(seconds) || seconds < 0.0) {
        return;
    }
    times.insert_or_assign(std::string(line.substr(space + 1)), seconds);
}

std::string bar(double share, int barWidth) {
    int filled = std::clamp(static_cast<int>(share * barWidth), 0, barWidth);
    return "[" + std::string(filled, '#') + std::string(barWidth - filled, '-') + "]";
}

} // namespace

TestTimes parseTestTimes(std::string_view text) {
    TestTimes times;
    while (!text.empty()) {
        std::size_t end = std::min(text.find('\n'), text.size());
        parseTimeLine(text.substr(0, end), times);
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return times;
}

std::string formatTestTimes(const std::vector<TestTime>& times) {
    std::string text;
    for (const TestTime& time : times) {
        text += std::format("{:.3f} {}\n", time.seconds, time.name);
    }
    return text;
}

std::vector<double> expectedTestSeconds(const std::vector<std::string_view>& names, const TestTimes& last) {
    double knownSeconds = 0.0;
    int knownCount = 0;
    for (std::string_view name : names) {
        if (auto found = last.find(name); found != last.end()) {
            knownSeconds += found->second;
            ++knownCount;
        }
    }
    double fallback = knownCount > 0 ? knownSeconds / knownCount : 1.0;

    std::vector<double> expected;
    expected.reserve(names.size());
    for (std::string_view name : names) {
        auto found = last.find(name);
        expected.push_back(found != last.end() ? found->second : fallback);
    }
    return expected;
}

// The pace so far scales the expected rest: a run going slower than last time (a busy machine) says so.
std::string progressLine(const ProgressState& state, int barWidth) {
    double share = state.expectedTotal > 0.0 ? std::clamp(state.expectedDone / state.expectedTotal, 0.0, 1.0) : 0.0;
    double rest = std::max(state.expectedTotal - state.expectedDone, 0.0);
    double secondsLeft = state.expectedDone > 0.0 ? rest * state.elapsed / state.expectedDone : rest;
    return std::format("{} {:3}%  {}/{}  ~{} s left  {}", bar(share, barWidth), static_cast<int>(share * 100.0),
                       state.done, state.total, std::lround(secondsLeft), state.current);
}

std::string finishedLine(const ProgressState& state, int barWidth) {
    return std::format("{} 100%  {}/{}  done in {} s", bar(1.0, barWidth), state.done, state.total,
                       std::lround(state.elapsed));
}

} // namespace test
