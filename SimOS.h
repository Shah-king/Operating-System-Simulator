#ifndef SIMOS_H
#define SIMOS_H
#include <string>
#include <vector>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>

struct FileReadRequest
{
    int PID{0};
    std::string fileName{""};
};

constexpr int NO_PROCESS{0};

class SimOS
{
public:
    explicit SimOS(int numberOfDisks);

    void NewProcess();
    void SimFork();
    void SimExit();
    void SimWait();
    void TimerInterrupt();
    void DiskReadRequest(int diskNumber, std::string fileName);
    void DiskJobCompleted(int diskNumber);

    int GetCPU();
    std::deque<int> GetReadyQueue();
    FileReadRequest GetDisk(int diskNumber);
    std::deque<FileReadRequest> GetDiskQueue(int diskNumber);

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
    std::vector<FileReadRequest> active;
    std::vector<std::deque<FileReadRequest>> queues;

    void ValidCPU() const;
    void ValidateDisk(int disk) const;
    void ScheduleNextProcess();
    void MakeRunnable(int pid);
    void AdvanceDisk(int disk);
    void Cleanup(int pid);
};
#endif
