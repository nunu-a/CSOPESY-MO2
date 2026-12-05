#include "instruction.h"

#include <cctype>
#include <sstream>
#include <vector>

namespace
{
    unsigned char uc(char c) { return static_cast<unsigned char>(c); }

    std::string trim(const std::string& s)
    {
        const auto first = s.find_first_not_of(" \t");
        if (first == std::string::npos)
            return "";
        const auto last = s.find_last_not_of(" \t");
        return s.substr(first, last - first + 1);
    }

    bool isVarName(const std::string& s)
    {
        if (s.empty() || !(std::isalpha(uc(s[0])) || s[0] == '_'))
            return false;
        for (char c : s)
            if (!(std::isalnum(uc(c)) || c == '_'))
                return false;
        return true;
    }

    bool parseLiteral(const std::string& s, std::uint32_t& out)
    {
        if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos)
            return false;
        try
        {
            const unsigned long long v = std::stoull(s);
            if (v > 0xFFFFFFFFULL)
                return false;
            out = static_cast<std::uint32_t>(v);
        }
        catch (...) { return false; }
        return true;
    }

    // Hex only, with a 0x prefix, as the spec requires
    bool parseAddress(const std::string& s, std::uint32_t& out)
    {
        if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
            return false;
        if (s.find_first_not_of("0123456789abcdefABCDEF", 2) != std::string::npos)
            return false;
        try
        {
            const unsigned long long v = std::stoull(s.substr(2), nullptr, 16);
            if (v > 0xFFFFFFFFULL)
                return false;
            out = static_cast<std::uint32_t>(v);
        }
        catch (...) { return false; }
        return true;
    }

    bool parseOperand(const std::string& s, Operand& out)
    {
        if (parseLiteral(s, out.literal))
        {
            out.isVar = false;
            return true;
        }
        if (isVarName(s))
        {
            out.isVar = true;
            out.name = s;
            return true;
        }
        return false;
    }

    bool bad(std::string& error)
    {
        error = "invalid command";
        return false;
    }

    // PRINT(), PRINT("text"), or PRINT("text" + var)
    bool parsePrint(const std::string& s, Instruction& out, std::string& error)
    {
        out.op = Op::Print;

        const std::size_t open = s.find('(');
        const std::size_t close = s.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close < open ||
            trim(s.substr(0, open)) != "PRINT" || !trim(s.substr(close + 1)).empty())
            return bad(error);

        const std::string inner = trim(s.substr(open + 1, close - open - 1));
        if (inner.empty())
            return true;                              // PRINT() prints the hello line

        out.printHasArgs = true;
        if (inner[0] != '"')
            return bad(error);

        std::string str;
        std::size_t i = 1;
        bool closed = false;
        while (i < inner.size())
        {
            if (inner[i] == '\\' && i + 1 < inner.size() && inner[i + 1] == '"')
            {
                str += '"';
                i += 2;
            }
            else if (inner[i] == '"')
            {
                closed = true;
                i++;
                break;
            }
            else
            {
                str += inner[i++];
            }
        }
        if (!closed)
            return bad(error);
        out.text = str;

        const std::string rest = trim(inner.substr(i));
        if (rest.empty())
            return true;
        if (rest[0] != '+')
            return bad(error);

        const std::string var = trim(rest.substr(1));
        if (!isVarName(var))
            return bad(error);

        out.a.isVar = true;
        out.a.name = var;
        out.printHasVar = true;
        return true;
    }
}

bool parseInstruction(const std::string& text, Instruction& out, std::string& error)
{
    const std::string s = trim(text);
    if (s.compare(0, 5, "PRINT") == 0)
        return parsePrint(s, out, error);

    std::istringstream in(s);
    std::vector<std::string> t;
    for (std::string tok; in >> tok; )
        t.push_back(tok);
    if (t.empty())
        return bad(error);

    const std::string& op = t[0];

    if (op == "DECLARE" && t.size() == 3)
    {
        out.op = Op::Declare;
        if (!isVarName(t[1]) || !parseOperand(t[2], out.a))
            return bad(error);
        out.target = t[1];
        return true;
    }

    if ((op == "ADD" || op == "SUBTRACT") && t.size() == 4)
    {
        out.op = (op == "ADD") ? Op::Add : Op::Subtract;
        if (!isVarName(t[1]) || !parseOperand(t[2], out.a) || !parseOperand(t[3], out.b))
            return bad(error);
        out.target = t[1];
        return true;
    }

    if (op == "SLEEP" && t.size() == 2)
    {
        out.op = Op::Sleep;
        out.a.isVar = false;
        if (!parseLiteral(t[1], out.a.literal))
            return bad(error);
        return true;
    }

    if (op == "READ" && t.size() == 3)
    {
        out.op = Op::Read;
        if (!isVarName(t[1]) || !parseAddress(t[2], out.address))
            return bad(error);
        out.target = t[1];
        return true;
    }

    if (op == "WRITE" && t.size() == 3)
    {
        out.op = Op::Write;
        if (!parseAddress(t[1], out.address) || !parseOperand(t[2], out.a))
            return bad(error);
        return true;
    }

    return bad(error);
}
