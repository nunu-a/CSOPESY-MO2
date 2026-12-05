#include "command_parser.h"
#include "process_memory.h"

#include <cctype>

namespace
{
    const char* const kUsage =
        "Usage: screen -s <name> <size> | screen -c <name> <size> \"<instructions>\" | "
        "screen -r <name> | screen -ls";

    ParsedCommand make(CommandKind kind)
    {
        ParsedCommand c;
        c.kind = kind;
        return c;
    }

    ParsedCommand invalid(const std::string& message)
    {
        ParsedCommand c;
        c.kind = CommandKind::Invalid;
        c.error = message;
        return c;
    }

    std::string trim(const std::string& s)
    {
        const auto first = s.find_first_not_of(" \t");
        if (first == std::string::npos)
            return "";
        const auto last = s.find_last_not_of(" \t");
        return s.substr(first, last - first + 1);
    }

    // Digits only. Rejects signs, words, and values too large for 64 bits.
    bool parseSize(const std::string& text, std::uint64_t& out)
    {
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
            return false;
        try { out = std::stoull(text); }
        catch (...) { return false; }
        return true;
    }

    // Splits on ';', trims each piece, and drops empty pieces
    std::vector<std::string> splitInstructions(const std::string& text)
    {
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (start <= text.size())
        {
            std::size_t end = text.find(';', start);
            if (end == std::string::npos)
                end = text.size();

            const std::string piece = trim(text.substr(start, end - start));
            if (!piece.empty())
                parts.push_back(piece);

            start = end + 1;
        }
        return parts;
    }
}

bool tokenize(const std::string& line, std::vector<std::string>& out)
{
    out.clear();
    const std::size_t n = line.size();
    std::size_t i = 0;

    while (i < n)
    {
        if (std::isspace(static_cast<unsigned char>(line[i])))
        {
            i++;
            continue;
        }

        std::string token;
        if (line[i] == '"')
        {
            i++;                                  // Skip the opening quote
            bool closed = false;
            while (i < n)
            {
                if (line[i] == '\\' && i + 1 < n && line[i + 1] == '"')
                {
                    token += '"';
                    i += 2;
                }
                else if (line[i] == '"')
                {
                    closed = true;
                    i++;
                    break;
                }
                else
                {
                    token += line[i++];
                }
            }
            if (!closed)
                return false;
        }
        else
        {
            while (i < n && !std::isspace(static_cast<unsigned char>(line[i])))
                token += line[i++];
        }

        out.push_back(token);
    }
    return true;
}

ParsedCommand parseCommand(const std::string& line)
{
    std::vector<std::string> t;
    if (!tokenize(line, t))
        return invalid("invalid command");          // Unclosed quote
    if (t.empty())
        return invalid("");                         // Blank line

    const std::string& cmd = t[0];

    if (t.size() == 1)
    {
        if (cmd == "initialize")                                          return make(CommandKind::Initialize);
        if (cmd == "exit")                                                return make(CommandKind::Exit);
        if (cmd == "scheduler-start" || cmd == "scheduler-test")          return make(CommandKind::SchedulerStart);
        if (cmd == "scheduler-stop")                                      return make(CommandKind::SchedulerStop);
        if (cmd == "process-smi")                                         return make(CommandKind::ProcessSmi);
        if (cmd == "vmstat")                                              return make(CommandKind::Vmstat);
        if (cmd == "report-util")                                         return make(CommandKind::ReportUtil);
        if (cmd == "screen")                                              return invalid(kUsage);
        return invalid("Unknown command.");
    }

    if (cmd != "screen")
        return invalid("Unknown command.");

    const std::string& option = t[1];

    if (option == "-ls" && t.size() == 2)
        return make(CommandKind::ScreenList);

    if (option == "-r" && t.size() == 3)
    {
        if (t[2].empty())
            return invalid(kUsage);
        ParsedCommand c = make(CommandKind::ScreenResume);
        c.name = t[2];
        return c;
    }

    if (option == "-s" && t.size() == 4)
    {
        std::uint64_t size = 0;
        if (t[2].empty())
            return invalid(kUsage);
        if (!parseSize(t[3], size) || !isValidProcessMemory(size))
            return invalid("invalid memory allocation");

        ParsedCommand c = make(CommandKind::ScreenStart);
        c.name = t[2];
        c.memSize = size;
        return c;
    }

    if (option == "-c" && t.size() == 5)
    {
        std::uint64_t size = 0;
        if (t[2].empty())
            return invalid(kUsage);
        if (!parseSize(t[3], size) || !isValidProcessMemory(size))
            return invalid("invalid memory allocation");

        std::vector<std::string> instructions = splitInstructions(t[4]);
        if (instructions.empty() || instructions.size() > 50)
            return invalid("invalid command");

        ParsedCommand c = make(CommandKind::ScreenCreate);
        c.name = t[2];
        c.memSize = size;
        c.instructions = instructions;
        return c;
    }

    return invalid(kUsage);
}
