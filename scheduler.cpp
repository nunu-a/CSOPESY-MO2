#include "scheduler.h"
#include "executor.h"
#include "utils.h"

#include <chrono>
#include <iomanip>
#include <sstream>

namespace
{
    // p01 .. p09, then p10 and up, as in MO1
    std::string nameFor(int n)
    {
        return (n < 10 ? "p0" : "p") + std::to_string(n);
    }
}

Scheduler::Scheduler(const Config& config)
    : cfg_(config),
      mm_(cfg_),
      store_("csopesy-backing-store.txt", static_cast<std::uint32_t>(cfg_.memPerFrame)),
      pager_(mm_, store_),
      rng_(std::random_device{}()),
      cores_(static_cast<std::size_t>(cfg_.numCpu))
{
}

Scheduler::~Scheduler()
{
    stop();
}

bool Scheduler::start()
{
    if (running_)
        return true;
    if (!store_.open())
        return false;

    running_ = true;
    worker_ = std::thread([this] {
        while (running_)
        {
            tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));   // One CPU cycle
        }
    });
    return true;
}

void Scheduler::stop()
{
    running_ = false;
    if (worker_.joinable())
        worker_.join();
}

bool Scheduler::spawn(const std::string& name, std::uint32_t memSize,
                      std::vector<Instruction> code)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return addLocked(name, memSize, std::move(code));
}

bool Scheduler::spawnRandom(const std::string& name, std::uint32_t memSize)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (findLocked(name))
        return false;
    return addLocked(name, memSize, generateInstructions(randomCount(), memSize, rng_));
}

void Scheduler::startGeneration()
{
    std::lock_guard<std::mutex> lock(mutex_);
    generating_ = true;
}

void Scheduler::stopGeneration()
{
    std::lock_guard<std::mutex> lock(mutex_);
    generating_ = false;
}

bool Scheduler::addLocked(const std::string& name, std::uint32_t memSize,
                          std::vector<Instruction> code)
{
    if (findLocked(name))
        return false;

    auto p = std::make_shared<Process>(nextPid_++, name, memSize,
                                       static_cast<std::uint32_t>(cfg_.memPerFrame),
                                       std::move(code));
    pager_.registerProcess(p->pid, &p->mem);
    processes_.push_back(p);

    // Full-process admission policy: a process is eligible only if its entire
    // virtual address space can fit in physical RAM. Eligible processes are
    // still admitted concurrently and compete for frames through FIFO demand
    // paging; this is necessary for the constrained-memory multitasking case.
    const std::uint64_t frameSize = mm_.frameSize();
    const std::uint64_t roundedFootprint =
        ((static_cast<std::uint64_t>(memSize) + frameSize - 1) / frameSize) * frameSize;
    if (roundedFootprint > mm_.totalBytes())
    {
        p->state = ProcState::BlockedMemory;
    }
    else
    {
        p->memoryAdmitted = true;
        ready_.push_back(p);
    }
    return true;
}

std::shared_ptr<Process> Scheduler::findLocked(const std::string& name) const
{
    for (const auto& p : processes_)
        if (p->name == name)
            return p;
    return nullptr;
}

// A random power of 2 from min-mem-per-proc to max-mem-per-proc
std::uint32_t Scheduler::randomSize()
{
    int lo = 0, hi = 0;
    while ((1ULL << lo) < cfg_.minMemPerProc) lo++;
    while ((1ULL << hi) < cfg_.maxMemPerProc) hi++;
    std::uniform_int_distribution<int> pick(lo, hi);
    return 1u << pick(rng_);
}

std::uint64_t Scheduler::randomCount()
{
    std::uniform_int_distribution<std::uint64_t> pick(cfg_.minIns, cfg_.maxIns);
    return pick(rng_);
}

void Scheduler::tick()
{
    std::lock_guard<std::mutex> lock(mutex_);
    cycles_++;

    if (generating_ && cycles_ % cfg_.batchProcessFreq == 0)
    {
        dummyCount_++;
        const std::uint32_t size = randomSize();
        addLocked(nameFor(dummyCount_), size, generateInstructions(randomCount(), size, rng_));
    }

    wakeSleepers();
    retryPageFaults();
    runCores();
    fillCores();
}

// Sleeping processes count down. At zero they rejoin the back of the ready queue.
void Scheduler::wakeSleepers()
{
    for (auto it = sleepers_.begin(); it != sleepers_.end(); )
    {
        if (--(*it)->sleepLeft == 0)
        {
            (*it)->state = ProcState::Ready;
            ready_.push_back(*it);
            it = sleepers_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

// Retry page faults without consuming a CPU core. A failed page-in is not
// treated as a ready process: it remains blocked until a frame can be obtained.
void Scheduler::retryPageFaults()
{
    for (auto it = pageFaultWaiters_.begin(); it != pageFaultWaiters_.end(); )
    {
        const auto& p = *it;
        const Instruction& ins = p->code[p->pc];
        const auto needed = pagesNeeded(ins, p->mem);
        bool loaded = true;
        for (std::uint32_t page : needed)
            if (!pager_.pageIn(p->pid, page, needed)) loaded = false;
        if (loaded)
        {
            p->state = ProcState::Ready;
            ready_.push_back(p);
            it = pageFaultWaiters_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void Scheduler::runCores()
{
    for (int c = 0; c < cfg_.numCpu; c++)
    {
        const std::shared_ptr<Process> p = cores_[c];
        if (!p)
        {
            idleTicks_++;
            continue;
        }
        activeTicks_++;

        // delay-per-exec is a short millisecond delay; the process retains
        // its core and does not consume another full scheduler cycle.
        if (std::chrono::steady_clock::now() >= p->readyAt)
            step(c, p);

        // Still on the core? Then this cycle counts toward the RR slice
        if (cores_[c] == p)
        {
            p->sliceUsed++;
            if (cfg_.scheduler == "rr" && p->sliceUsed >= cfg_.quantumCycles)
                preempt(c);
        }
    }
}

void Scheduler::step(int c, const std::shared_ptr<Process>& p)
{
    Process& proc = *p;
    const Instruction& ins = proc.code[proc.pc];
    const ExecResult r = executeInstruction(ins, proc.mem, mm_, proc.name);

    switch (r.status)
    {
    case ExecResult::Status::Violation:
        proc.violationAddress = r.address;
        proc.finishTime = clockNow();
        proc.state = ProcState::Violated;
        pager_.releaseProcess(proc.pid);
        release(c);
        return;

    case ExecResult::Status::PageFault:
        // Keep FIFO demand paging. If no eligible frame can be obtained,
        // block the process and retry on a later scheduler tick.
        {
            const auto needed = pagesNeeded(ins, proc.mem);
            bool loaded = true;
            for (std::uint32_t page : needed)
                if (!pager_.pageIn(proc.pid, page, needed)) loaded = false;
            if (loaded)
            {
                proc.state = ProcState::Ready;
                ready_.push_back(p);
            }
            else
            {
                proc.state = ProcState::Waiting;
                pageFaultWaiters_.push_back(p);
            }
        }
        release(c);
        return;

    case ExecResult::Status::Sleep:
        if (r.ticks > 0)
        {
            proc.pc++;
            proc.sleepLeft = r.ticks;
            proc.state = ProcState::Waiting;
            sleepers_.push_back(p);
            release(c);
            return;
        }
        break;                            // SLEEP 0 does nothing

    case ExecResult::Status::Done:
        break;
    }

    if (!r.output.empty())
        proc.addLog(c, r.output);

    proc.pc++;
    proc.readyAt = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(cfg_.delaysPerExec);

    if (proc.finished())
    {
        proc.finishTime = clockNow();
        proc.state = ProcState::Finished;
        pager_.releaseProcess(proc.pid);
        release(c);
        return;
    }

}

void Scheduler::preempt(int c)
{
    const std::shared_ptr<Process> p = cores_[c];
    p->state = ProcState::Ready;
    ready_.push_back(p);
    release(c);
}

void Scheduler::release(int c)
{
    if (cores_[c])
        cores_[c]->core = -1;
    cores_[c].reset();
}

// Each free core takes the process at the front of the ready queue
void Scheduler::fillCores()
{
    for (int c = 0; c < cfg_.numCpu && !ready_.empty(); c++)
    {
        if (cores_[c])
            continue;

        std::shared_ptr<Process> p = ready_.front();
        ready_.pop_front();
        if (!p->memoryAdmitted)
        {
            p->state = ProcState::BlockedMemory;
            continue;
        }
        p->state = ProcState::Running;
        p->core = c;
        p->sliceUsed = 0;
        cores_[c] = p;
    }
}

int Scheduler::busyCoresLocked() const
{
    int busy = 0;
    for (const auto& p : cores_)
        if (p) busy++;
    return busy;
}

std::uint64_t Scheduler::residentBytesLocked(int pid) const
{
    std::uint64_t frames = 0;
    for (int i = 0; i < static_cast<int>(mm_.frameCount()); i++)
    {
        const Frame& f = mm_.frame(i);
        if (f.used && f.pid == pid)
            frames++;
    }
    return frames * mm_.frameSize();
}

std::string Scheduler::screenList()
{
    std::lock_guard<std::mutex> lock(mutex_);
    const int busy = busyCoresLocked();

    std::ostringstream out;
    out << "CPU utilization: " << busy * 100 / cfg_.numCpu << "%\n";
    out << "Cores used: " << busy << "\n";
    out << "Cores available: " << cfg_.numCpu - busy << "\n\n";
    out << "---------------------------------------\n";

    out << "Running processes:\n";
    for (int c = 0; c < cfg_.numCpu; c++)
    {
        const auto& p = cores_[c];
        if (!p) continue;
        out << std::left << std::setw(12) << p->name
            << "(" << p->startTime << ")  Core: " << c << "   "
            << p->pc << " / " << p->code.size() << "\n";
    }

    out << "\nFinished processes:\n";
    for (const auto& p : processes_)
    {
        if (p->state != ProcState::Finished) continue;
        out << std::left << std::setw(12) << p->name
            << "(" << p->startTime << ")  Finished  "
            << p->code.size() << " / " << p->code.size() << "\n";
    }

    out << "\nShut down (memory violation):\n";
    for (const auto& p : processes_)
    {
        if (p->state != ProcState::Violated) continue;
        out << std::left << std::setw(12) << p->name
            << "(" << p->startTime << ")  Shut down at " << p->finishTime
            << "  " << p->pc << " / " << p->code.size() << "\n";
    }

    out << "\nBlocked (insufficient physical memory):\n";
    for (const auto& p : processes_)
    {
        if (p->state != ProcState::BlockedMemory) continue;
        out << std::left << std::setw(12) << p->name
            << "(" << p->startTime << ")  Blocked  0 / " << p->code.size() << "\n";
    }

    out << "---------------------------------------\n";
    return out.str();
}

std::string Scheduler::processSmi()
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::uint64_t total = mm_.totalBytes();
    const std::uint64_t used = mm_.usedBytes();
    const int cpuUtil = busyCoresLocked() * 100 / cfg_.numCpu;

    std::ostringstream out;
    out << "\n-------------------------------------------\n";
    out << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n";
    out << "-------------------------------------------\n";
    out << "CPU-Util: " << cpuUtil << "%\n";
    out << "Memory Usage: " << used << "B / " << total << "B\n";
    out << "Memory Util: " << used * 100 / total << "%\n";
    out << "===========================================\n";
    out << "Running processes and memory usage:\n";
    out << "-------------------------------------------\n";

    for (const auto& p : processes_)
    {
        if (p->state == ProcState::Finished || p->state == ProcState::Violated)
            continue;
        out << p->name << " " << residentBytesLocked(p->pid) << "B\n";
    }
    out << "-------------------------------------------\n";
    return out.str();
}

std::string Scheduler::vmstat()
{
    std::lock_guard<std::mutex> lock(mutex_);

    // Active memory: every frame in use. Finished and violated processes
    // have released theirs, so used and active are the same here.
    const std::uint64_t used = mm_.usedBytes();

    std::ostringstream out;
    out << "total memory:      " << mm_.totalBytes() << " bytes\n";
    out << "used memory:       " << used << " bytes\n";
    out << "active memory:     " << used << " bytes\n";
    out << "free memory:       " << mm_.freeBytes() << " bytes\n";
    out << "idle cpu ticks:    " << idleTicks_ << "\n";
    out << "active cpu ticks:  " << activeTicks_ << "\n";
    out << "total cpu ticks:   " << idleTicks_ + activeTicks_ << "\n";
    out << "num paged in:      " << pager_.pagedIn() << "\n";
    out << "num paged out:     " << pager_.pagedOut() << "\n";
    return out.str();
}

std::string Scheduler::processDetail(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto p = findLocked(name);
    if (!p)
        return "Process not found.\n";

    std::ostringstream out;
    out << "Process name: " << p->name << "\n";
    out << "ID: " << p->pid << "\n";
    out << "Logs:\n";
    for (const auto& line : p->logs)
        out << line << "\n";
    out << "\nCurrent instruction line: " << p->pc << "\n";
    out << "Lines of code: " << p->code.size() << "\n";

    if (p->state == ProcState::Finished)
        out << "\nFinished!\n";
    if (p->state == ProcState::Violated)
        out << "\nShut down due to memory access violation at " << p->finishTime
            << ". 0x" << std::hex << p->violationAddress << std::dec << " invalid.\n";
    return out.str();
}

bool Scheduler::attach(const std::string& name, std::string& message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto p = findLocked(name);

    if (!p || p->state == ProcState::Finished)
    {
        message = "Process " + name + " not found.\n";
        return false;
    }
    if (p->state == ProcState::Violated)
    {
        std::ostringstream out;
        out << "Process " << name << " shut down due to memory access violation error that occurred at "
            << p->finishTime << ". 0x" << std::hex << p->violationAddress << " invalid.\n";
        message = out.str();
        return false;
    }
    return true;
}
