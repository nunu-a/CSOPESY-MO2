#pragma once
#include <cstdint>
#include <string>

enum class Op { Print, Declare, Add, Subtract, Sleep, Read, Write };

// A value: either a literal number or a variable name
struct Operand
{
    bool          isVar   = false;
    std::string   name;              // Variable name, when isVar
    std::uint32_t literal = 0;       // Literal value, when !isVar
};

struct Instruction
{
    Op op = Op::Print;
    std::string   target;            // Destination variable: DECLARE, ADD, SUBTRACT, READ
    Operand       a;                 // DECLARE value; ADD/SUBTRACT first source; SLEEP ticks;
                                     // WRITE value; PRINT variable
    Operand       b;                 // ADD/SUBTRACT second source
    std::uint32_t address = 0;       // READ/WRITE address
    std::string   text;              // PRINT string
    bool          printHasArgs = false;   // false for PRINT()
    bool          printHasVar  = false;   // true for PRINT("..." + var)
};

// Parses one instruction string from screen -c or scheduler-start.
// On failure returns false and sets error to "invalid command".
bool parseInstruction(const std::string& text, Instruction& out, std::string& error);
