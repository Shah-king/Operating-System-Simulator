#include "SimOS.h"
#include <algorithm>

void SimOS::ValidCPU() const {
    if (!cpu) throw std::logic_error("No process is currently using the CPU");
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

void SimOS::Cleanup(int pid) {
    std::erase(ready, pid);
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

int SimOS::GetCPU() { return cpu; }
std::deque<int> SimOS::GetReadyQueue() { return ready; }
