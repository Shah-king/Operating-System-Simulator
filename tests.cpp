#include "Baseline.h"
#include <gtest/gtest.h>
#include <random>

class OS : public testing::Test {
protected:
    SimOS s{2, 32, 16};
    void pair() { s.NewProcess(); s.NewProcess(); }
    void read() { s.DiskReadRequest(0, "data"); }
};

TEST_F(OS, Idle) { EXPECT_EQ(s.GetCPU(), NO_PROCESS); }
TEST_F(OS, IdleErrors) {
    EXPECT_THROW(s.SimWait(), std::logic_error);
    EXPECT_THROW(s.TimerInterrupt(), std::logic_error);
    EXPECT_THROW(s.SimFork(), std::logic_error);
    EXPECT_THROW(s.SimExit(), std::logic_error);
    EXPECT_THROW(read(), std::logic_error);
    EXPECT_THROW(s.AccessMemoryAddress(0), std::logic_error);
}
TEST_F(OS, Dispatch) { pair(); EXPECT_EQ(s.GetCPU(), 1); }
TEST_F(OS, RoundRobin) {
    pair(); s.NewProcess();
    for (int pid : {2,3,1,2}) { s.TimerInterrupt(); EXPECT_EQ(s.GetCPU(), pid); }
}
TEST_F(OS, Solo) { s.NewProcess(); s.TimerInterrupt(); EXPECT_TRUE(s.GetReadyQueue().empty()); }
TEST_F(OS, ExitDispatch) { pair(); s.SimExit(); EXPECT_EQ(s.GetCPU(), 2); }
TEST_F(OS, ForkQueues) {
    pair(); s.SimFork();
    EXPECT_EQ(s.GetReadyQueue(), (std::deque<int>{2,3}));
}
TEST_F(OS, ChildlessWait) { pair(); s.SimWait(); EXPECT_EQ(s.GetCPU(), 1); }
TEST_F(OS, WaitBlocks) { s.NewProcess(); s.SimFork(); s.SimWait(); EXPECT_EQ(s.GetCPU(), 2); }
TEST_F(OS, WakeParent) {
    s.NewProcess(); s.SimFork(); s.SimWait(); s.SimExit();
    EXPECT_EQ(s.GetCPU(), 1);
}
TEST_F(OS, ReapOnce) {
    s.NewProcess(); s.SimFork(); s.SimFork(); s.TimerInterrupt(); s.SimExit();
    s.TimerInterrupt(); s.SimWait(); EXPECT_EQ(s.GetCPU(), 1);
    s.SimWait(); EXPECT_EQ(s.GetCPU(), 3);
}
TEST_F(OS, Cascade) {
    s.NewProcess(); s.SimFork(); s.TimerInterrupt(); s.SimFork();
    s.TimerInterrupt(); s.SimExit(); EXPECT_EQ(s.GetCPU(), 0);
    EXPECT_TRUE(s.GetReadyQueue().empty());
}
TEST_F(OS, DiskBounds) {
    EXPECT_THROW(s.GetDisk(-1), std::out_of_range);
    EXPECT_THROW(s.GetDiskQueue(2), std::out_of_range);
}
TEST_F(OS, EmptyCompletion) { s.DiskJobCompleted(0); EXPECT_EQ(s.GetCPU(), 0); }
TEST_F(OS, DiskBlocks) { s.NewProcess(); read(); EXPECT_EQ(s.GetCPU(), 0); }
TEST_F(OS, DiskWake) { s.NewProcess(); read(); s.DiskJobCompleted(0); EXPECT_EQ(s.GetCPU(), 1); }
TEST_F(OS, DiskFIFO) {
    pair(); s.NewProcess(); read(); read(); read(); s.DiskJobCompleted(0);
    EXPECT_EQ(s.GetDisk(0).PID, 2);
    auto q = s.GetDiskQueue(0); ASSERT_EQ(q.size(), 1u); EXPECT_EQ(q.front().PID, 3);
}
TEST_F(OS, IndependentDisks) {
    pair(); read(); s.DiskReadRequest(1,"other"); s.DiskJobCompleted(1);
    EXPECT_EQ(s.GetCPU(), 2); EXPECT_EQ(s.GetDisk(0).PID, 1);
}
TEST_F(OS, CancelActiveAndQueued) {
    s.NewProcess(); s.SimFork(); s.SimFork(); s.NewProcess();
    s.TimerInterrupt(); read(); read(); read(); s.SimExit();
    EXPECT_EQ(s.GetDisk(0).PID, 4); EXPECT_TRUE(s.GetDiskQueue(0).empty());
}
TEST_F(OS, SamePage) {
    s.NewProcess(); s.AccessMemoryAddress(16); s.AccessMemoryAddress(31);
    EXPECT_EQ(s.GetMemory().size(), 1u);
}
TEST_F(OS, Isolation) {
    pair(); s.AccessMemoryAddress(16); s.TimerInterrupt(); s.AccessMemoryAddress(16);
    EXPECT_EQ(s.GetMemory().size(), 2u);
}
TEST_F(OS, Lru) {
    s.NewProcess();
    for (int a : {16,32,16,48}) s.AccessMemoryAddress(a);
    auto m = s.GetMemory(); ASSERT_EQ(m.size(), 2u);
    EXPECT_EQ(m[0].pageNumber, 1u); EXPECT_EQ(m[1].pageNumber, 3u);
}
TEST_F(OS, Reuse) {
    pair(); s.AccessMemoryAddress(16); s.TimerInterrupt(); s.AccessMemoryAddress(16);
    s.TimerInterrupt(); s.SimExit(); s.AccessMemoryAddress(32);
    auto m = s.GetMemory(); ASSERT_EQ(m.size(), 2u);
    EXPECT_EQ(m[0].frameNumber, 0u); EXPECT_EQ(m[0].pageNumber, 2u);
}
TEST_F(OS, FreeDescendants) {
    s.NewProcess(); s.SimFork(); s.TimerInterrupt(); s.AccessMemoryAddress(32);
    read(); s.SimExit(); EXPECT_TRUE(s.GetMemory().empty());
}
TEST_F(OS, PageZero) {
    s.NewProcess(); s.AccessMemoryAddress(0); s.AccessMemoryAddress(15);
    EXPECT_EQ(s.GetMemory().size(), 1u);
}
TEST_F(OS, Config) {
    EXPECT_THROW(SimOS(1, 16, 0), std::invalid_argument);
    EXPECT_THROW(SimOS(-1, 16, 1), std::invalid_argument);
    EXPECT_THROW(SimOS(0, 15, 16), std::invalid_argument);
}
TEST_F(OS, IndependentCopy) {
    s.NewProcess(); s.AccessMemoryAddress(0);
    SimOS copy = s;
    copy.AccessMemoryAddress(0); copy.SimExit();
    EXPECT_EQ(s.GetMemory().size(), 1u);
}
TEST_F(OS, Differential) {
    SimOS os(0, 17 * 16, 16);
    Baseline ref(17);
    os.NewProcess(); os.NewProcess();
    std::mt19937 rng(42);
    for (int i = 0; i < 5000; ++i) {
        if (rng() % 3 == 0) os.TimerInterrupt();
        auto addr = rng() % 256;
        os.AccessMemoryAddress(addr);
        ref.access(os.GetCPU(), addr / 16);
        ASSERT_EQ(ref.faults, os.GetPageFaults());
        auto a = ref.snapshot(), b = os.GetMemory();
        ASSERT_EQ(a.size(), b.size());
        for (size_t j = 0; j < a.size(); ++j) {
            ASSERT_EQ(a[j].frameNumber, b[j].frameNumber);
            ASSERT_EQ(a[j].pageNumber, b[j].pageNumber);
            ASSERT_EQ(a[j].PID, b[j].PID);
        }
    }
}
TEST_F(OS, RandomTransitions) {
    std::mt19937 rng(87);
    std::set<int> live;
    int next = 1;
    for (int i = 0; i < 3000; ++i) {
        int pid = s.GetCPU();
        int op = rng() % 7;
        if (op == 0 || live.empty()) { s.NewProcess(); live.insert(next++); }
        else if (!pid || op == 1) s.DiskJobCompleted(rng() % 2);
        else if (op == 2) { s.SimExit(); live.erase(pid); }
        else if (op == 3) s.DiskReadRequest(rng() % 2, "file");
        else if (op == 4) s.TimerInterrupt();
        else s.AccessMemoryAddress(rng() % 128);
        std::set<int> seen;
        if (s.GetCPU()) seen.insert(s.GetCPU());
        for (int p : s.GetReadyQueue()) ASSERT_TRUE(seen.insert(p).second);
        for (int d : {0,1}) {
            int p = s.GetDisk(d).PID;
            if (p) { ASSERT_TRUE(seen.insert(p).second); }
            for (auto& r : s.GetDiskQueue(d)) ASSERT_TRUE(seen.insert(r.PID).second);
        }
        ASSERT_EQ(seen, live);
        for (auto m : s.GetMemory()) ASSERT_TRUE(live.contains(m.PID));
    }
}
