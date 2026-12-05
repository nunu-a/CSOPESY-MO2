#include "memory_manager.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

MemoryManager::MemoryManager(const Config& config)
    : frameSize_(static_cast<std::uint32_t>(config.memPerFrame)),
      frameCount_(static_cast<std::uint32_t>(config.maxOverallMem / config.memPerFrame)),
      bytes_(static_cast<std::size_t>(config.maxOverallMem), std::uint8_t{ 0 }),
      frames_(frameCount_)
{
    for (std::uint32_t i = 0; i < frameCount_; i++)
        freeFrames_.insert(static_cast<int>(i));
}

void MemoryManager::checkFrame(int index) const
{
    if (index < 0 || static_cast<std::uint32_t>(index) >= frameCount_)
        throw std::out_of_range("frame index out of range");
}

void MemoryManager::checkU16Address(std::uint32_t addr) const
{
    if (addr % 2 != 0)
        throw MemoryAccessViolation(addr, "uint16 address must be even");
    if (static_cast<std::uint64_t>(addr) + 2 > bytes_.size())
        throw MemoryAccessViolation(addr, "address outside physical memory");
}

int MemoryManager::allocateFrame(int pid, int page, std::uint64_t tick)
{
    if (freeFrames_.empty())
        return -1;

    const int index = *freeFrames_.begin();
    freeFrames_.erase(freeFrames_.begin());

    Frame& f = frames_[index];
    f.used = true;
    f.pid = pid;
    f.page = page;
    f.loadedAt = tick;
    f.lastUsed = tick;

    std::fill_n(bytes_.data() + static_cast<std::size_t>(index) * frameSize_,
                frameSize_, std::uint8_t{ 0 });
    return index;
}

void MemoryManager::releaseFrame(int index)
{
    checkFrame(index);
    if (!frames_[index].used)
        return;

    frames_[index] = Frame{};
    freeFrames_.insert(index);
}

void MemoryManager::touchFrame(int index, std::uint64_t tick)
{
    checkFrame(index);
    frames_[index].lastUsed = tick;
}

const Frame& MemoryManager::frame(int index) const
{
    checkFrame(index);
    return frames_[index];
}

std::uint16_t MemoryManager::readU16(std::uint32_t addr) const
{
    checkU16Address(addr);
    return static_cast<std::uint16_t>(bytes_[addr] | (bytes_[addr + 1] << 8));
}

void MemoryManager::writeU16(std::uint32_t addr, std::uint16_t value)
{
    checkU16Address(addr);
    bytes_[addr]     = static_cast<std::uint8_t>(value & 0xFF);
    bytes_[addr + 1] = static_cast<std::uint8_t>(value >> 8);
}

std::vector<std::uint8_t> MemoryManager::readFrame(int index) const
{
    checkFrame(index);
    const std::size_t start = static_cast<std::size_t>(index) * frameSize_;
    return std::vector<std::uint8_t>(bytes_.data() + start,
                                     bytes_.data() + start + frameSize_);
}

void MemoryManager::writeFrame(int index, const std::vector<std::uint8_t>& data)
{
    checkFrame(index);
    if (data.size() != frameSize_)
        throw std::invalid_argument("frame data must be exactly one frame long");

    std::copy(data.begin(), data.end(),
              bytes_.data() + static_cast<std::size_t>(index) * frameSize_);
}
