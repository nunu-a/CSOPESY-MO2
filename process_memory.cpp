#include "process_memory.h"

#include <stdexcept>

std::size_t ProcessMemory::pagesFor(std::uint32_t memSize, std::uint32_t pageSize)
{
    if (memSize == 0 || pageSize == 0)
        throw std::invalid_argument("process and page sizes must be positive");
    // Round up, so a process smaller than one frame still takes a whole frame
    return (static_cast<std::size_t>(memSize) + pageSize - 1) / pageSize;
}

ProcessMemory::ProcessMemory(std::uint32_t memSize, std::uint32_t pageSize)
    : memSize_(memSize),
      pageSize_(pageSize),
      pageTable_(pagesFor(memSize, pageSize))
{
}

bool ProcessMemory::declareVariable(const std::string& name)
{
    if (symbols_.count(name))
        return true;                                  // Already declared
    if (symbols_.size() >= static_cast<std::size_t>(maxVariables()))
        return false;                                 // Symbol table is full

    symbols_[name] = static_cast<std::uint32_t>(symbols_.size()) * 2;
    return true;
}

bool ProcessMemory::hasVariable(const std::string& name) const
{
    return symbols_.count(name) != 0;
}

std::uint32_t ProcessMemory::variableAddress(const std::string& name) const
{
    return symbols_.at(name);
}

Translation ProcessMemory::translate(std::uint32_t vaddr) const
{
    Translation t;

    // 64-bit math so vaddr + 2 cannot wrap around
    if (vaddr % 2 != 0 || static_cast<std::uint64_t>(vaddr) + 2 > memSize_)
    {
        t.status = Translation::Status::Violation;
        return t;
    }

    const std::uint32_t page   = vaddr / pageSize_;
    const std::uint32_t offset = vaddr % pageSize_;
    const PageTableEntry& entry = pageTable_[page];

    if (!entry.valid)
    {
        t.status = Translation::Status::PageFault;
        t.page   = page;
        return t;
    }

    t.status   = Translation::Status::Hit;
    t.physAddr = static_cast<std::uint32_t>(entry.frame) * pageSize_ + offset;
    return t;
}

PageTableEntry& ProcessMemory::pageEntry(std::uint32_t page)
{
    return pageTable_.at(page);
}

const PageTableEntry& ProcessMemory::pageEntry(std::uint32_t page) const
{
    return pageTable_.at(page);
}
