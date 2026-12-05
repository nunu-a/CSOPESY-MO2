#include "backing_store.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace
{
    int hexDigit(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        throw std::runtime_error("corrupt backing store entry");
    }
}

std::string BackingStore::header(int pid, std::uint32_t page)
{
    std::ostringstream h;
    h << "PID " << std::setw(10) << pid
      << " PAGE " << std::setw(10) << page << '\n';
    return h.str();
}

BackingStore::BackingStore(std::string path, std::uint32_t pageSize)
    : path_(std::move(path)), pageSize_(pageSize)
{
    headerLen_ = header(0, 0).size();   // Always 31 characters
    slotSize_  = headerLen_ + 2 * static_cast<std::size_t>(pageSize_) + 1;
}

bool BackingStore::open()
{
    // Binary mode keeps '\n' one byte, so slot offsets are exact on Windows
    file_.open(path_, std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
    slots_.clear();
    nextSlot_ = 0;
    return file_.is_open();
}

void BackingStore::write(int pid, std::uint32_t page, const std::vector<std::uint8_t>& data)
{
    if (data.size() != pageSize_)
        throw std::invalid_argument("backing store page must be exactly one page long");

    const Key key{ pid, page };
    std::streamoff offset;

    auto it = slots_.find(key);
    if (it != slots_.end())
    {
        offset = it->second;                // Reuse the page's slot
    }
    else
    {
        offset = nextSlot_;                 // New page: append a slot
        slots_[key] = offset;
        nextSlot_ += static_cast<std::streamoff>(slotSize_);
    }

    std::ostringstream hex;
    hex << std::uppercase << std::hex << std::setfill('0');
    for (std::uint8_t b : data)
        hex << std::setw(2) << static_cast<int>(b);

    file_.clear();
    file_.seekp(offset);
    file_ << header(pid, page) << hex.str() << '\n';
    file_.flush();                          // Keep the file current at all times
}

bool BackingStore::read(int pid, std::uint32_t page, std::vector<std::uint8_t>& out)
{
    const auto it = slots_.find(Key{ pid, page });
    if (it == slots_.end())
        return false;

    std::string hex(2 * static_cast<std::size_t>(pageSize_), '0');

    file_.clear();
    file_.seekg(it->second + static_cast<std::streamoff>(headerLen_));
    file_.read(&hex[0], static_cast<std::streamsize>(hex.size()));
    if (!file_)
    {
        file_.clear();
        return false;
    }

    out.resize(pageSize_);
    for (std::uint32_t i = 0; i < pageSize_; i++)
        out[i] = static_cast<std::uint8_t>(hexDigit(hex[2 * i]) * 16 + hexDigit(hex[2 * i + 1]));
    return true;
}
