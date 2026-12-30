#ifndef SIMOS_H
#define SIMOS_H
#include <string>
#include <vector>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>

constexpr int NO_PROCESS{0};

class SimOS
{
public:

    void NewProcess();
    void SimFork();
    void SimExit();
    void SimWait();
    void TimerInterrupt();

    int GetCPU();
    std::deque<int> GetReadyQueue();

private:
    enum State { READY, RUNNING, BLOCKED, ZOMBIE };

    struct ProcessInfo
    {
        int parentPID{NO_PROCESS};
        std::set<int> children;
        State state{State::READY};
        bool waiting{false};
    };

    int cpu = NO_PROCESS, nextPID = 1;
    std::deque<int> ready;
    std::map<int, ProcessInfo> processes;

    void ValidCPU() const;
    void ScheduleNextProcess();
    void MakeRunnable(int pid);
    void Cleanup(int pid);
};
#endif
