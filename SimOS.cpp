#include "SimOS.h"
#include <algorithm>

SimOS::SimOS(int disks, Index bytes, unsigned int size) : pageSize(size) {
    if (disks < 0 || !size || bytes < size)
        throw std::invalid_argument("Require nonnegative disk count and at least one full nonzero page");
    capacity = bytes / size;
    active.resize(disks);
    queues.resize(disks);
}

void SimOS::ValidCPU() const {
    if (!cpu) throw std::logic_error("No process is currently using the CPU");
}

void SimOS::ValidateDisk(int disk) const {
    if (disk < 0 || static_cast<size_t>(disk) >= active.size())
        throw std::out_of_range("Invalid disk number");
}

void SimOS::ScheduleNextProcess() {
    if (cpu || ready.empty()) return;
    cpu = ready.front();
    ready.pop_front();
    processes.at(cpu).state = RUNNING;
}

void SimOS::MakeRunnable(int pid) {
    auto& p = processes.at(pid);
    p.state = READY;
    p.waiting = false;
    ready.push_back(pid);
    ScheduleNextProcess();
}

void SimOS::NewProcess() {
    int pid = nextPID++;
    processes.try_emplace(pid);
    MakeRunnable(pid);
}

void SimOS::SimFork() {
    ValidCPU();
    int child = nextPID++;
    processes[child].parentPID = cpu;
    processes.at(cpu).children.insert(child);
    MakeRunnable(child);
}

void SimOS::TimerInterrupt() {
    ValidCPU();
    int pid = cpu;
    cpu = NO_PROCESS;
    MakeRunnable(pid);
}

void SimOS::SimWait() {
    ValidCPU();
    auto& p = processes.at(cpu);
    if (p.children.empty()) return;
    for (int child : p.children) {
        if (processes.at(child).state == ZOMBIE) {
            p.children.erase(child);
            processes.erase(child);
            return;
        }
    }
    p.state = BLOCKED;
    p.waiting = true;
    cpu = NO_PROCESS;
    ScheduleNextProcess();
}

void SimOS::DiskReadRequest(int disk, std::string name) {
    ValidCPU();
    ValidateDisk(disk);
    FileReadRequest request{cpu, std::move(name)};
    if (active[disk].PID) queues[disk].push_back(std::move(request));
    else active[disk] = std::move(request);
    processes.at(cpu).state = BLOCKED;
    cpu = NO_PROCESS;
    ScheduleNextProcess();
}

void SimOS::AdvanceDisk(int disk) {
    auto& q = queues[disk];
    if (q.empty()) active[disk] = {};
    else {
        active[disk] = std::move(q.front());
        q.pop_front();
    }
}

void SimOS::DiskJobCompleted(int disk) {
    ValidateDisk(disk);
    int pid = active[disk].PID;
    if (!pid) return;
    AdvanceDisk(disk);
    MakeRunnable(pid);
}

void SimOS::Cleanup(int pid) {
    std::erase(ready, pid);
    for (size_t d = 0; d < queues.size(); ++d) {
        std::erase_if(queues[d], [pid](const auto& r) { return r.PID == pid; });
        if (active[d].PID == pid) AdvanceDisk(static_cast<int>(d));
    }
    for (auto it = memory.recent.begin(); it != memory.recent.end();) {
        if (it->PID == pid) {
            memory.freeFrames.push(it->frameNumber);
            memory.lookup.erase({pid, it->pageNumber});
            it = memory.recent.erase(it);
        } else ++it;
    }
}

void SimOS::SimExit() {
    ValidCPU();
    int pid = cpu;
    auto& p = processes.at(pid);
    std::vector<int> pending(p.children.begin(), p.children.end());
    p.children.clear();
    while (!pending.empty()) {
        int child = pending.back();
        pending.pop_back();
        auto& children = processes.at(child).children;
        pending.insert(pending.end(), children.begin(), children.end());
        Cleanup(child);
        processes.erase(child);
    }
    Cleanup(pid);
    cpu = NO_PROCESS;
    int parent = p.parentPID;
    if (parent && !processes.at(parent).waiting) {
        p.state = ZOMBIE;
    } else {
        processes.erase(pid);
        if (parent) {
            processes.at(parent).children.erase(pid);
            MakeRunnable(parent);
        }
    }
    ScheduleNextProcess();
}

// Iterators in a copied index must point into the new list.
SimOS::Memory::Memory(const Memory& other)
    : recent(other.recent), freeFrames(other.freeFrames), next(other.next), faults(other.faults) {
    for (auto it = recent.begin(); it != recent.end(); ++it)
        lookup.emplace(Page{it->PID, it->pageNumber}, it);
}

void SimOS::AccessMemoryAddress(Index address) {
    ValidCPU();
    Page key{cpu, address / pageSize};
    auto& pages = memory.recent;
    auto hit = memory.lookup.find(key);
    if (hit != memory.lookup.end()) {
        pages.splice(pages.begin(), pages, hit->second);
        return;
    }

    ++memory.faults;
    Index frame;
    if (!memory.freeFrames.empty()) {
        frame = memory.freeFrames.top();
        memory.freeFrames.pop();
    } else if (memory.next < capacity) {
        frame = memory.next++;
    } else {
        auto victim = pages.back();
        frame = victim.frameNumber;
        memory.lookup.erase({victim.PID, victim.pageNumber});
        pages.pop_back();
    }
    pages.push_front({key.second, frame, cpu});
    memory.lookup.emplace(key, pages.begin());
}

MemoryUsage SimOS::GetMemory() {
    MemoryUsage result(memory.recent.begin(), memory.recent.end());
    std::sort(result.begin(), result.end(), [](auto& a, auto& b) {
        return a.frameNumber < b.frameNumber;
    });
    return result;
}

int SimOS::GetCPU() { return cpu; }
std::deque<int> SimOS::GetReadyQueue() { return ready; }

FileReadRequest SimOS::GetDisk(int disk) {
    ValidateDisk(disk);
    return active[disk];
}

std::deque<FileReadRequest> SimOS::GetDiskQueue(int disk) {
    ValidateDisk(disk);
    return queues[disk];
}
