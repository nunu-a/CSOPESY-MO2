#pragma once
#include "instruction.h"
#include "memory_manager.h"
#include "process_memory.h"

#include <cstdint>
#include <string>

struct ExecResult
{
    enum class Status { Done, PageFault, Violation, Sleep };

    Status        status  = Status::Done;
    std::uint32_t page    = 0;       // PageFault: virtual page to bring in
    std::uint32_t address = 0;       // Violation: the bad address
    std::uint32_t ticks   = 0;       // Sleep: ticks to wait
    std::string   output;            // PRINT: text to log
};

// Runs one instruction. If a page it needs is missing, nothing changes and the
// result is PageFault. Load the page, then run the same instruction again.
ExecResult executeInstruction(const Instruction& ins, ProcessMemory& pm,
                              MemoryManager& mm, const std::string& processName);
