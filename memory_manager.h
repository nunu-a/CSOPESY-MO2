#pragma once
#include "config.h"

#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

// Bookkeeping for one physical frame
struct Frame
{
    bool          used     = false;
    int           pid      = -1;     // Owning process, -1 when free
    int           page     = -1;     // Virtual page held here, -1 when free
    std::uint64_t loadedAt = 0;      // Tick when loaded (FIFO)
    std::uint64_t lastUsed = 0;      // Tick of last access
};

// Thrown when a READ or WRITE breaks the memory rules: odd or out-of-range address
class MemoryAccessViolation : public std::runtime_error
{
public:
    MemoryAccessViolation(std::uint32_t addr, const std::string& reason)
        : std::runtime_error(reason), address(addr) {}

    std::uint32_t address;
};

// Owns the emulated physical memory: one byte array split into equal frames.
class MemoryManager
{
public:
    explicit MemoryManager(const Config& config);

    std::uint32_t frameSize()  const { return frameSize_; }
    std::uint32_t frameCount() const { return frameCount_; }
    std::uint64_t totalBytes() const { return bytes_.size(); }
    std::uint32_t freeFrameCount() const { return static_cast<std::uint32_t>(freeFrames_.size()); }
    std::uint64_t usedBytes() const
    {
        return static_cast<std::uint64_t>(frameCount_ - freeFrames_.size()) * frameSize_;
    }
    std::uint64_t freeBytes() const { return totalBytes() - usedBytes(); }

    // Takes the lowest-numbered free frame and zeroes it. Returns -1 if none is free.
    int  allocateFrame(int pid, int page, std::uint64_t tick);

    // Returns a frame to the free pool. Does nothing if it is already free.
    void releaseFrame(int index);

    void touchFrame(int index, std::uint64_t tick);

    const Frame& frame(int index) const;

    // Physical byte access. Values are little-endian.
    std::uint16_t readU16(std::uint32_t physAddr) const;
    void          writeU16(std::uint32_t physAddr, std::uint16_t value);

    // Whole-frame copies, for the backing store
    std::vector<std::uint8_t> readFrame(int index) const;
    void writeFrame(int index, const std::vector<std::uint8_t>& data);

private:
    void checkFrame(int index) const;
    void checkU16Address(std::uint32_t addr) const;

    std::uint32_t frameSize_;
    std::uint32_t frameCount_;
    std::vector<std::uint8_t> bytes_;    // All of physical memory
    std::vector<Frame> frames_;
    std::set<int> freeFrames_;           // Ordered, so the lowest index is taken first
};
