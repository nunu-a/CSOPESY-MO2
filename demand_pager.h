#pragma once
#include "backing_store.h"
#include "instruction.h"
#include "memory_manager.h"
#include "process_memory.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

// Pages an instruction needs resident: page 0 if it touches variables, and the
// memory page for READ/WRITE. Call only after the address check has passed.
std::vector<std::uint32_t> pagesNeeded(const Instruction& ins, const ProcessMemory& pm);

// Demand paging with FIFO replacement.
class DemandPager
{
public:
    DemandPager(MemoryManager& mm, BackingStore& store);

    // Must be called when a process is created. The ProcessMemory must outlive its registration.
    void registerProcess(int pid, ProcessMemory* pm);

    // Makes `page` of process `pid` resident. Pages in `pinned` are never evicted.
    // Returns false if every candidate frame is pinned.
    bool pageIn(int pid, std::uint32_t page, const std::vector<std::uint32_t>& pinned);

    // Frees every frame a finished or violated process holds. Nothing is written back.
    void releaseProcess(int pid);

    std::uint64_t pagedIn()  const { return pagedIn_; }
    std::uint64_t pagedOut() const { return pagedOut_; }

private:
    bool evictOne(int faultingPid, const std::vector<std::uint32_t>& pinned);

    MemoryManager& mm_;
    BackingStore& store_;
    std::unordered_map<int, ProcessMemory*> processes_;
    std::uint64_t loadSeq_ = 0;     // Load order for FIFO
    std::uint64_t pagedIn_ = 0;
    std::uint64_t pagedOut_ = 0;
};
