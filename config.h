#pragma once
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <set>
#include <string>
#include <vector>

// Settings from config.txt. Every key is required; there are no defaults.
struct Config
{
    int           numCpu           = 0;   // [1, 128]
    std::string   scheduler;              // "fcfs" or "rr"
    std::uint64_t quantumCycles    = 0;   // [0, 2^32]; must be >= 1 when scheduler is rr
    std::uint64_t batchProcessFreq = 0;   // [1, 2^32]
    std::uint64_t minIns           = 0;   // [1, 2^32]
    std::uint64_t maxIns           = 0;   // [1, 2^32]
    std::uint64_t delaysPerExec    = 0;   // [0, 2^32]
    std::uint64_t maxOverallMem    = 0;   // power of 2 in [8, 2^16]
    std::uint64_t memPerFrame      = 0;   // power of 2 in [8, 2^16]
    std::uint64_t minMemPerProc    = 0;   // power of 2 in [8, 2^16]
    std::uint64_t maxMemPerProc    = 0;   // power of 2 in [8, 2^16]
};

namespace config_detail
{
    inline bool isPowerOfTwo(std::uint64_t v)
    {
        return v != 0 && (v & (v - 1)) == 0;
    }

    // Digits only, so signs and words are rejected
    inline bool parseU64(const std::string& text, std::uint64_t& out)
    {
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
            return false;
        try { out = std::stoull(text); }
        catch (...) { return false; }
        return true;
    }

    inline bool readRanged(const std::string& key, const std::string& text,
        std::uint64_t lo, std::uint64_t hi, std::uint64_t& out,
        std::vector<std::string>& errors)
    {
        std::uint64_t v = 0;
        if (!parseU64(text, v))
        {
            errors.push_back(key + ": '" + text + "' is not a whole number");
            return false;
        }
        if (v < lo || v > hi)
        {
            errors.push_back(key + ": " + text + " is out of range [" +
                std::to_string(lo) + ", " + std::to_string(hi) + "]");
            return false;
        }
        out = v;
        return true;
    }

    // Config memory sizes: powers of 2 from 8 to 2^16 (see option C)
    inline bool readMemory(const std::string& key, const std::string& text,
        std::uint64_t& out, std::vector<std::string>& errors)
    {
        if (!readRanged(key, text, 8, 65536, out, errors))
            return false;
        if (!isPowerOfTwo(out))
        {
            errors.push_back(key + ": " + text + " must be a power of 2");
            return false;
        }
        return true;
    }
}

// Reads whitespace-separated "name value" pairs. Appends every problem to
// `errors` and returns false if there is any. Prints nothing and exits nothing.
inline bool loadConfig(const std::string& path, Config& config,
    std::vector<std::string>& errors)
{
    using namespace config_detail;

    std::ifstream file(path);
    if (!file)
    {
        errors.push_back("Could not open " + path);
        return false;
    }

    std::set<std::string> seen;
    std::string key, value;

    while (file >> key)
    {
        if (!(file >> value))
        {
            errors.push_back(key + ": no value given");
            break;
        }

        if (!seen.insert(key).second)
        {
            errors.push_back(key + ": appears more than once");
            continue;
        }

        std::uint64_t v = 0;
        const std::uint64_t max32 = 4294967296ULL;   // 2^32

        if (key == "num-cpu")
        {
            if (readRanged(key, value, 1, 128, v, errors))
                config.numCpu = static_cast<int>(v);
        }
        else if (key == "scheduler")
        {
            std::string s = value;
            s.erase(std::remove(s.begin(), s.end(), '"'), s.end());   // Accept "rr" or rr
            if (s == "fcfs" || s == "rr")
                config.scheduler = s;
            else
                errors.push_back("scheduler: '" + value + "' must be \"fcfs\" or \"rr\"");
        }
        else if (key == "quantum-cycles")
        {
            if (readRanged(key, value, 0, max32, v, errors))
                config.quantumCycles = v;
        }
        else if (key == "batch-process-freq")
        {
            if (readRanged(key, value, 1, max32, v, errors))
                config.batchProcessFreq = v;
        }
        else if (key == "min-ins")
        {
            if (readRanged(key, value, 1, max32, v, errors))
                config.minIns = v;
        }
        else if (key == "max-ins")
        {
            if (readRanged(key, value, 1, max32, v, errors))
                config.maxIns = v;
        }
        else if (key == "delay-per-exec")
        {
            if (readRanged(key, value, 0, max32, v, errors))
                config.delaysPerExec = v;
        }
        else if (key == "max-overall-mem")
        {
            if (readMemory(key, value, v, errors))
                config.maxOverallMem = v;
        }
        else if (key == "mem-per-frame")
        {
            if (readMemory(key, value, v, errors))
                config.memPerFrame = v;
        }
        else if (key == "min-mem-per-proc")
        {
            if (readMemory(key, value, v, errors))
                config.minMemPerProc = v;
        }
        else if (key == "max-mem-per-proc")
        {
            if (readMemory(key, value, v, errors))
                config.maxMemPerProc = v;
        }
        else
        {
            errors.push_back(key + ": unknown key");
        }
    }

    const std::vector<std::string> required = {
        "num-cpu", "scheduler", "quantum-cycles", "batch-process-freq",
        "min-ins", "max-ins", "delay-per-exec", "max-overall-mem",
        "mem-per-frame", "min-mem-per-proc", "max-mem-per-proc"
    };
    for (const std::string& name : required)
    {
        if (!seen.count(name))
            errors.push_back(name + ": missing");
    }

    // Cross-field checks only run when every field is valid
    if (errors.empty())
    {
        if (config.scheduler == "rr" && config.quantumCycles == 0)
            errors.push_back("quantum-cycles: must be at least 1 when scheduler is \"rr\"");
        if (config.minIns > config.maxIns)
            errors.push_back("min-ins must not be greater than max-ins");
        if (config.minMemPerProc > config.maxMemPerProc)
            errors.push_back("min-mem-per-proc must not be greater than max-mem-per-proc");
        if (config.memPerFrame > config.maxOverallMem)
            errors.push_back("mem-per-frame must not be greater than max-overall-mem");
    }

    return errors.empty();
}
