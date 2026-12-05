#pragma once
#include "backing_store.h"
#include "config.h"
#include "demand_pager.h"
#include "instruction.h"
#include "memory_manager.h"
#include "process.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

class Scheduler
{
public:
    explicit Scheduler(const Config& config);
    ~Scheduler();

    bool start();                 // Opens the backing store and starts the CPU thread
    void stop();

    bool spawn(const std::string& name, std::uint32_t memSize,
               std::vector<Instruction> code);                        // screen -c
    bool spawnRandom(const std::string& name, std::uint32_t memSize); // screen -s
    void startGeneration();       // scheduler-start
    void stopGeneration();        // scheduler-stop

    // Reporting. Each takes the lock, so it sees one consistent tick.
    std::string screenList();                                    // screen -ls
    std::string processSmi();                                    // process-smi
    std::string vmstat();                                        // vmstat
    std::string processDetail(const std::string& name);          // process-smi inside a screen
    bool attach(const std::string& name, std::string& message);  // screen -r

private:
    void tick();
    void wakeSleepers();
    void retryPageFaults();
    void runCores();
    void step(int core, const std::shared_ptr<Process>& p);
    void preempt(int core);
    void release(int core);
    void fillCores();

    bool addLocked(const std::string& name, std::uint32_t memSize,
                   std::vector<Instruction> code);
    std::shared_ptr<Process> findLocked(const std::string& name) const;
    std::uint32_t randomSize();
    std::uint64_t randomCount();
    int busyCoresLocked() const;
    std::uint64_t residentBytesLocked(int pid) const;

    Config cfg_;
    MemoryManager mm_;
    BackingStore store_;
    DemandPager pager_;
    std::mt19937 rng_;

    std::mutex mutex_;            // Guards everything below
    std::thread worker_;
    std::atomic<bool> running_{ false };
    bool generating_ = false;

    std::uint64_t cycles_ = 0;
    std::uint64_t activeTicks_ = 0;   // Core-cycles spent running a process
    std::uint64_t idleTicks_ = 0;     // Core-cycles with nothing to run
    int nextPid_ = 1;
    int dummyCount_ = 0;

    std::vector<std::shared_ptr<Process>> cores_;      // nullptr = free core
    std::deque<std::shared_ptr<Process>> ready_;
    std::deque<std::shared_ptr<Process>> pageFaultWaiters_;
    std::vector<std::shared_ptr<Process>> sleepers_;
    std::vector<std::shared_ptr<Process>> processes_;  // All, including finished
};
