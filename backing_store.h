#pragma once
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Backing store in a text file. Each (pid, page) pair has one fixed-size slot,
// reused every time that page is evicted:
//   PID <pid, right-aligned in 10 chars> PAGE <page, right-aligned in 10 chars>
//   <two hex digits per byte, one page of bytes>
class BackingStore
{
public:
    BackingStore(std::string path, std::uint32_t pageSize);

    // Creates or empties the file. Call once at initialize.
    bool open();

    // Saves one page. data must be exactly one page long.
    void write(int pid, std::uint32_t page, const std::vector<std::uint8_t>& data);

    // Loads a saved page. Returns false if that page was never saved.
    bool read(int pid, std::uint32_t page, std::vector<std::uint8_t>& out);

private:
    using Key = std::pair<int, std::uint32_t>;

    static std::string header(int pid, std::uint32_t page);

    std::string    path_;
    std::uint32_t  pageSize_;
    std::size_t    headerLen_ = 0;
    std::size_t    slotSize_  = 0;
    std::fstream   file_;
    std::map<Key, std::streamoff> slots_;   // (pid, page) -> offset in file
    std::streamoff nextSlot_ = 0;
};
