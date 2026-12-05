#include "demand_pager.h"

#include <algorithm>

std::vector<std::uint32_t> pagesNeeded(const Instruction& ins, const ProcessMemory& pm)
{
    std::vector<std::uint32_t> pages;

    const bool touchesVars = !ins.target.empty() || ins.a.isVar || ins.b.isVar;
    if (touchesVars)
        pages.push_back(0);

    if (ins.op == Op::Read || ins.op == Op::Write)
    {
        const std::uint32_t page = ins.address / pm.pageSize();
        if (std::find(pages.begin(), pages.end(), page) == pages.end())
            pages.push_back(page);
    }
    return pages;
}

DemandPager::DemandPager(MemoryManager& mm, BackingStore& store)
    : mm_(mm), store_(store)
{
}

void DemandPager::registerProcess(int pid, ProcessMemory* pm)
{
    processes_[pid] = pm;
}

bool DemandPager::pageIn(int pid, std::uint32_t page, const std::vector<std::uint32_t>& pinned)
{
    ProcessMemory& pm = *processes_.at(pid);
    if (pm.pageEntry(page).valid)
        return true;

    int frame = mm_.allocateFrame(pid, static_cast<int>(page), loadSeq_++);
    if (frame < 0)
    {
        if (!evictOne(pid, pinned))
            return false;                           // Every frame is pinned
        frame = mm_.allocateFrame(pid, static_cast<int>(page), loadSeq_++);
    }

    // allocateFrame zeroed the frame. Fill it if this page was saved before.
    std::vector<std::uint8_t> data;
    if (store_.read(pid, page, data))
        mm_.writeFrame(frame, data);

    PageTableEntry& entry = pm.pageEntry(page);
    entry.valid = true;
    entry.frame = frame;
    pagedIn_++;
    return true;
}

bool DemandPager::evictOne(int faultingPid, const std::vector<std::uint32_t>& pinned)
{
    // FIFO: the unpinned used frame with the smallest load number
    int victim = -1;
    for (int i = 0; i < static_cast<int>(mm_.frameCount()); i++)
    {
        const Frame& f = mm_.frame(i);
        if (!f.used)
            continue;

        const bool isPinned = f.pid == faultingPid &&
            std::find(pinned.begin(), pinned.end(), static_cast<std::uint32_t>(f.page)) != pinned.end();
        if (isPinned)
            continue;

        if (victim < 0 || f.loadedAt < mm_.frame(victim).loadedAt)
            victim = i;
    }
    if (victim < 0)
        return false;

    const Frame vf = mm_.frame(victim);             // Copy: the frame is freed below

    PageTableEntry& entry = processes_.at(vf.pid)->pageEntry(static_cast<std::uint32_t>(vf.page));
    entry.valid = false;
    entry.frame = -1;

    store_.write(vf.pid, static_cast<std::uint32_t>(vf.page), mm_.readFrame(victim));
    mm_.releaseFrame(victim);
    pagedOut_++;
    return true;
}

void DemandPager::releaseProcess(int pid)
{
    for (int i = 0; i < static_cast<int>(mm_.frameCount()); i++)
    {
        const Frame& f = mm_.frame(i);
        if (f.used && f.pid == pid)
            mm_.releaseFrame(i);
    }
    processes_.erase(pid);
}
