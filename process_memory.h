#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

constexpr std::uint32_t SYMBOL_TABLE_BYTES = 64;

// Sizes screen -s and screen -c accept (spec: 2^6 to 2^16)
inline bool isValidProcessMemory(std::uint64_t bytes)
{
    return bytes >= 64 && bytes <= 65536 && (bytes & (bytes - 1)) == 0;
}

struct PageTableEntry
{
    bool valid = false;   // True while the page is in a frame
    int  frame = -1;      // Frame index when valid
};

struct Translation
{
    enum class Status { Hit, PageFault, Violation };

    Status        status   = Status::Violation;
    std::uint32_t physAddr = 0;   // Set when Hit
    std::uint32_t page     = 0;   // Set when PageFault
};

// One process's virtual address space and symbol table.
class ProcessMemory
{
public:
    ProcessMemory(std::uint32_t memSize, std::uint32_t pageSize);

    std::uint32_t size()      const { return memSize_; }
    std::uint32_t pageSize()  const { return pageSize_; }
    std::uint32_t pageCount() const { return static_cast<std::uint32_t>(pageTable_.size()); }

    // The symbol table is the first 64 bytes, or the whole process if it is smaller
    std::uint32_t maxVariables() const { return std::min(SYMBOL_TABLE_BYTES, memSize_) / 2; }

    // Returns false if the symbol table is full (the declaration is ignored)
    bool declareVariable(const std::string& name);
    bool hasVariable(const std::string& name) const;
    std::uint32_t variableAddress(const std::string& name) const;   // Requires hasVariable

    // Checks a uint16 access. Odd or out-of-range addresses are violations.
    Translation translate(std::uint32_t vaddr) const;

    PageTableEntry&       pageEntry(std::uint32_t page);
    const PageTableEntry& pageEntry(std::uint32_t page) const;

private:
    static std::size_t pagesFor(std::uint32_t memSize, std::uint32_t pageSize);

    std::uint32_t memSize_;
    std::uint32_t pageSize_;
    std::vector<PageTableEntry> pageTable_;
    std::unordered_map<std::string, std::uint32_t> symbols_;   // name -> virtual address
};
