# SimOS · C++20 operating system simulator

SimOS is a single-core, event-driven library. A caller supplies timer ticks, disk completions and process operations. A deterministic trace makes it possible to replay a scheduling or memory bug without relying on wall-clock timing.

## Build and run

Use CMake 3.24+ and a C++20 compiler. The first configure downloads hash-pinned GoogleTest 1.15.2. For offline builds add `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/absolute/path/to/googletest-1.15.2` or disable tests with `-DBUILD_TESTING=OFF`.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
./build/release/simos_bench > results.csv
```

For multi-configuration generators use `--config Release` for the build, `-C Release` for CTest and the executable under `Release/`. Link the `simos` target to use the library.

```cpp
#include "SimOS.h"

int main() {
    SimOS os(1, 8192, 4096);
    os.NewProcess();               // PID 1
    os.SimFork();                  // PID 2 joins the ready queue
    os.SimWait();                  // PID 2 runs
    os.AccessMemoryAddress(0);     // first page fault
    os.DiskReadRequest(0, "log");  // CPU idle
    os.DiskJobCompleted(0);
    os.SimExit();                  // child exits and wakes PID 1
    return os.GetCPU() == 1 ? 0 : 1;
}
```

## Architecture

```mermaid
flowchart LR
    Events --> CPU[Single CPU]
    Ready[FIFO ready queue] --> CPU
    CPU -->|quantum expires| Ready
    CPU -->|read| Disk[Active request + FIFO per disk]
    Disk -->|completion| Ready
    CPU --> Processes[Process table and family tree]
    CPU --> Index[PID and page hash index]
    Index --> LRU[Resident pages in recency order]
    Heap[Released frame min-heap] --> LRU
```

```mermaid
stateDiagram-v2
    [*] --> Ready : new or fork
    Ready --> Running : dispatch
    Running --> Ready : timer
    Running --> Blocked : disk read or wait for live child
    Blocked --> Ready : disk completion or child exit
    Running --> Zombie : exit with nonwaiting parent
    Zombie --> [*] : parent waits
    Running --> [*] : root exits or waiting parent reaps
```

PID 0 means idle. Waiting without children returns immediately. A wait reaps one zombie in ascending PID order before considering blocking. Exiting removes descendants, including blocked processes, and releases their frames. A zombie holds no frames. Disk IDs start at zero. Negative disk counts, zero page size and RAM smaller than one page are rejected. Partial trailing frames are ignored.

## Memory design

Pages are private to a PID. Page zero is valid. `GetPageFaults()` counts misses over the simulator lifetime. A miss loads immediately, without issuing disk I/O. Fresh frame numbers are assigned lazily so very large simulated RAM does not require a large initial allocation.

| Operation | Original ordered frame map | Indexed LRU |
|---|---|---|
| Resident lookup and promotion | O(n) worst case | O(1) average |
| Choose victim | O(n) | O(1) |
| Replace at capacity | O(n) | O(1) average |
| Reuse lowest released frame | Up to O(n log n) | O(log f) |
| Frame-ordered snapshot | O(n) | O(n log n) |

Here n counts resident pages and f counts released frames. The index costs extra storage per page. Cleanup scans resident pages once per exiting process and pushes released frames into the heap. The optimization targets frequent accesses, with more expensive snapshots and cleanup.

## Verification

On Linux, run the same sanitizer configuration as the GCC and Clang GitHub Actions jobs.

```sh
cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Debug -DSANITIZE=ON
cmake --build build/check --parallel
ctest --test-dir build/check --output-on-failure
```

The suite covers scheduling, wait and reaping, disk cancellation, invalid inputs, independent copies and frame reuse. A seeded test compares every frame and cumulative faults after 5,000 accesses across two processes. Another checks that each live independent process occupies exactly one CPU, ready or disk slot across 3,000 operations.

## Memory benchmark

[Recorded CSV](benchmark.csv) reports median elapsed seconds and accesses per second across five cold-start runs per case. The benchmark alternates execution order and excludes trace generation, construction and validation. It checks final frame contents and total faults on every trial. The reference retains the original ordered-map scans with page zero corrected. It accepts precomputed pages while SimOS also performs CPU validation and address translation.

Each trace contains 20,000 accesses with 4 KiB pages and one PID. Sequential visits unique pages. Random samples twice the frame capacity. Locality draws 90% from a hot set one eighth of capacity and the rest from the random range. Both stochastic traces use MT19937 seeded with 42. Results measure simulated memory operations only and vary with hardware and system load.

Recorded on Ubuntu under WSL, Intel family 6 model 186, GCC 13.3 Release.

| Frames | Sequential speedup | Random speedup | Locality speedup |
|---:|---:|---:|---:|
| 64 | 13.5× | 9.4× | 4.8× |
| 256 | 32.2× | 30.3× | 9.6× |
| 1024 | 259.1× | 77.2× | 93.8× |
| 4096 | 1176.5× | 636.5× | 271.4× |

Random throughput in millions of accesses per second. Each pair shows the scan first and indexed LRU second. Each block represents approximately 0.5 million. Dots denote values below half a block.

```text
Frames   Throughput
   64    █████                                           2.71
         ███████████████████████████████████████████████████25.35
  256    █                                               0.58
         ███████████████████████████████████             17.60
 1024    ·                                               0.17
         ███████████████████████████                     13.47
 4096    ·                                               0.03
         ███████████████████████████████████             17.58
```

The gap grows as frame scans become longer. Traces with a hot set benefit less because they avoid many eviction scans. Short indexed timings are particularly sensitive to scheduling noise.

## Future multicore work

The current API assumes one caller and one running PID. A multicore extension would give each core a running PID, coordinate dispatch through a shared ready queue and serialize exit and I/O completion against process ownership. Replay event logs against the single-core model before measuring lock contention or scaling.

