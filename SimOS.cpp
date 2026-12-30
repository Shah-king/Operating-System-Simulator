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
    std::erase_if(frames, [pid](const auto& f) { return f.second.pid == pid; });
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

void SimOS::AccessMemoryAddress(Index address) {
    ValidCPU();
    int pid = cpu;
    Index page = address / pageSize;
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

MemoryUsage SimOS::GetMemory() {
    MemoryUsage out;
    for (auto& [id, f] : frames) out.push_back({f.page, id, f.pid});
    return out;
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
