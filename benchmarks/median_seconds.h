#pragma once

#include <algorithm>
#include <chrono>
#include <functional>
#include <vector>

// The benchmarks' timer: a measuring tool, not the engine, so it reads the OS clock directly, as the test runner does.
namespace benchmark {

// The median over rounds of the seconds one run of work takes.
inline double medianSeconds(int rounds, const std::function<void()>& work) {
    std::vector<double> seconds;
    for (int round = 0; round < rounds; ++round) {
        const auto start = std::chrono::steady_clock::now();
        work();
        seconds.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    std::ranges::sort(seconds);
    return seconds[rounds / 2];
}

} // namespace benchmark
