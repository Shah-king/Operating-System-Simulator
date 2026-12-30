#pragma once
#include "SimOS.h"

// Original timestamp and ordered frame scan, with page zero enabled.
class Baseline {
    using Index = unsigned long long;
    struct Frame { int pid; Index page, last; };
    std::map<Index, Frame> frames;
    Index capacity, tick = 0;
public:
    Index faults = 0;
    explicit Baseline(Index count) : capacity(count) {}
    void access(int pid, Index page) {
        ++tick;
        for (auto& [id, f] : frames) {
            if (f.pid == pid && f.page == page) {
                f.last = tick;
                return;
            }
        }
        ++faults;
        Index victim = 0;
        if (frames.size() < capacity) {
            while (frames.count(victim)) ++victim;
        } else {
            Index oldest = tick + 1;
            for (auto& [id, f] : frames) {
                if (f.last < oldest) {
                    oldest = f.last;
                    victim = id;
                }
            }
        }
        frames[victim] = {pid, page, tick};
    }
    MemoryUsage snapshot() const {
        MemoryUsage out;
        for (auto& [id, f] : frames) out.push_back({f.page, id, f.pid});
        return out;
    }
};
