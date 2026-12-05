#pragma once
#include "instruction.h"
#include "process_memory.h"

#include <chrono>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

enum class ProcState { Ready, Running, Waiting, BlockedMemory, Finished, Violated };

class Process
{
public:
    Process(int pid, std::string name, std::uint32_t memSize,
            std::uint32_t pageSize, std::vector<Instruction> code);

    void addLog(int core, const std::string& message);
    bool finished() const { return pc >= code.size(); }

    const int pid;
    const std::string name;
    ProcessMemory mem;
    const std::vector<Instruction> code;

    std::string startTime;
    std::string finishTime;               // HH:MM:SS, once finished or violated
    std::size_t pc = 0;                   // Next instruction to run
    ProcState state = ProcState::Ready;
    int core = -1;
    std::chrono::steady_clock::time_point readyAt{}; // delay-per-exec deadline
    std::uint64_t sleepLeft = 0;          // Cycles left in a SLEEP
    std::uint64_t sliceUsed = 0;          // Cycles on the core in this RR slice
    bool memoryAdmitted = false;          // Process size is eligible for physical memory
    std::uint32_t violationAddress = 0;   // Set when state == Violated
    std::vector<std::string> logs;
};

// Random instructions for scheduler-start and screen -s
std::vector<Instruction> generateInstructions(std::uint64_t count,
                                              std::uint32_t memSize,
                                              std::mt19937& rng);
