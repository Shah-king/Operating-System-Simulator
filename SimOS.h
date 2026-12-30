#ifndef SIMOS_H
#define SIMOS_H
#include <list>
#include <queue>
#include <unordered_map>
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

struct MemoryItem
{
    unsigned long long pageNumber;
    unsigned long long frameNumber;
    int PID;
};

using MemoryUsage = std::vector<MemoryItem>;

constexpr int NO_PROCESS{0};

class SimOS
{
public:
    SimOS(int numberOfDisks, unsigned long long amountOfRAM, unsigned int pageSize);

    void NewProcess();
    void SimFork();
    void SimExit();
    void SimWait();
    void TimerInterrupt();
    void DiskReadRequest(int diskNumber, std::string fileName);
    void DiskJobCompleted(int diskNumber);
    void AccessMemoryAddress(unsigned long long address);

    unsigned long long GetPageFaults() const { return memory.faults; }
    int GetCPU();
    std::deque<int> GetReadyQueue();
    MemoryUsage GetMemory();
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

    using Index = unsigned long long;
    using Page = std::pair<int, Index>;
    struct Hash {
        size_t operator()(Page key) const {
            return std::hash<Index>{}(key.second) ^ (std::hash<int>{}(key.first) * 2654435761u);
        }
    };
    struct Memory {
        std::list<MemoryItem> recent;
        std::unordered_map<Page, std::list<MemoryItem>::iterator, Hash> lookup;
        std::priority_queue<Index, std::vector<Index>, std::greater<Index>> freeFrames;
        Index next = 0, faults = 0;

        Memory() = default;
        Memory(const Memory& other);
        Memory(Memory&&) = default;
        Memory& operator=(Memory&&) = default;
        Memory& operator=(const Memory& other) { return *this = Memory(other); }
    } memory;

    int cpu = NO_PROCESS, nextPID = 1;
    Index pageSize, capacity;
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
