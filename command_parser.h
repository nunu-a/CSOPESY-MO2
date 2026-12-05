#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class CommandKind
{
    Initialize,      // initialize
    ScreenStart,     // screen -s <name> <size>
    ScreenCreate,    // screen -c <name> <size> "<instructions>"
    ScreenResume,    // screen -r <name>
    ScreenList,      // screen -ls
    SchedulerStart,  // scheduler-start (also accepted as scheduler-test)
    SchedulerStop,   // scheduler-stop
    ProcessSmi,      // process-smi
    Vmstat,          // vmstat
    ReportUtil,      // report-util
    Exit,            // exit
    Invalid          // Print `error`. An empty error means a blank line: print nothing.
};

struct ParsedCommand
{
    CommandKind kind = CommandKind::Invalid;
    std::string name;                        // Process name, for screen commands
    std::uint64_t memSize = 0;               // Process size in bytes, for -s and -c
    std::vector<std::string> instructions;   // 1 to 50 entries, for -c
    std::string error;                       // Message when kind == Invalid
};

// Splits a line into tokens. Text in double quotes is one token, without the
// quotes. Inside quotes, \" gives a literal quote. Returns false if a quote is never closed.
bool tokenize(const std::string& line, std::vector<std::string>& out);

// Parses one line typed at the root prompt. Does not execute anything.
ParsedCommand parseCommand(const std::string& line);
