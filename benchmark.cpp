#include "Baseline.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <random>
#include <string_view>

using Clock = std::chrono::steady_clock;
constexpr int countAccesses = 20000;

void compare(int frames, std::string_view pattern) {
    std::mt19937 rng(42);
    std::vector<unsigned> pages;
    for (int i = 0; i < countAccesses; ++i) {
        unsigned page = i;
        if (pattern == "random") page = rng() % (2 * frames);
        if (pattern == "locality")
            page = rng() % 10 ? rng() % (frames / 8) : rng() % (2 * frames);
        pages.push_back(page);
    }
    std::array<double, 5> scan{}, indexed{};
    unsigned long long faults = 0;
    for (int trial = 0; trial < 5; ++trial) {
        Baseline ref(frames);
        SimOS os(0, frames * 4096ULL, 4096);
        os.NewProcess();
        auto runScan = [&] {
            auto start = Clock::now();
            for (auto p : pages) ref.access(1, p);
            scan[trial] = std::chrono::duration<double>(Clock::now() - start).count();
        };
        auto runIndex = [&] {
            auto start = Clock::now();
            for (auto p : pages) os.AccessMemoryAddress(p * 4096ULL);
            indexed[trial] = std::chrono::duration<double>(Clock::now() - start).count();
        };
        if (trial % 2) { runIndex(); runScan(); }
        else { runScan(); runIndex(); }
        faults = os.GetPageFaults();
        auto a = ref.snapshot(), b = os.GetMemory();
        if (ref.faults != faults || !std::equal(a.begin(), a.end(), b.begin(), b.end(),
                [](auto x, auto y) { return x.frameNumber == y.frameNumber &&
                    x.pageNumber == y.pageNumber && x.PID == y.PID; }))
            throw std::logic_error("Memory results differ");
    }
    std::sort(scan.begin(), scan.end());
    std::sort(indexed.begin(), indexed.end());
    std::cout << pattern << ',' << frames << ',' << countAccesses << ',' << faults << ','
              << 1.0 - double(faults) / countAccesses << ',' << scan[2] << ',' << indexed[2]
              << ',' << countAccesses / scan[2] << ',' << countAccesses / indexed[2]
              << ',' << scan[2] / indexed[2] << std::endl;
}

int main() {
    std::cout << "pattern,frames,accesses,faults,hit_rate,scan_s,indexed_s,scan_per_s,indexed_per_s,speedup\n";
    for (int frames : {64, 256, 1024, 4096})
        for (auto pattern : {"sequential", "random", "locality"}) compare(frames, pattern);
}
