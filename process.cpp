#include "process.h"
#include "utils.h"

#include <utility>

namespace
{
    Operand lit(std::uint32_t v)
    {
        Operand o;
        o.literal = v;
        return o;
    }

    Operand var(const std::string& name)
    {
        Operand o;
        o.isVar = true;
        o.name = name;
        return o;
    }

    const char* const kVarNames[] = { "varA", "varB", "varC", "varD" };
}

Process::Process(int pid, std::string name, std::uint32_t memSize,
                 std::uint32_t pageSize, std::vector<Instruction> code)
    : pid(pid), name(std::move(name)), mem(memSize, pageSize),
      code(std::move(code)), startTime(currentTimestamp())
{
}

void Process::addLog(int core, const std::string& message)
{
    logs.push_back("(" + currentTimestamp() + ") Core:" + std::to_string(core)
                   + " \"" + message + "\"");
}

std::vector<Instruction> generateInstructions(std::uint64_t count,
                                              std::uint32_t memSize,
                                              std::mt19937& rng)
{
    std::uniform_int_distribution<int> roll(0, 99);
    std::uniform_int_distribution<int> pickVar(0, 3);
    std::uniform_int_distribution<std::uint32_t> pickLit(0, 100);
    std::uniform_int_distribution<std::uint32_t> pickSlot(0, memSize / 2 - 1);
    std::uniform_int_distribution<std::uint32_t> pickSleep(1, 3);

    std::vector<Instruction> code;
    code.reserve(static_cast<std::size_t>(count));

    for (std::uint64_t i = 0; i < count; i++)
    {
        Instruction ins;
        const int r = roll(rng);

        if (r < 20)                              // PRINT with no args
        {
            ins.op = Op::Print;
        }
        else if (r < 35)                         // DECLARE
        {
            ins.op = Op::Declare;
            ins.target = kVarNames[pickVar(rng)];
            ins.a = lit(pickLit(rng));
        }
        else if (r < 50)                         // ADD
        {
            ins.op = Op::Add;
            ins.target = kVarNames[pickVar(rng)];
            ins.a = var(kVarNames[pickVar(rng)]);
            ins.b = lit(pickLit(rng));
        }
        else if (r < 60)                         // SUBTRACT
        {
            ins.op = Op::Subtract;
            ins.target = kVarNames[pickVar(rng)];
            ins.a = var(kVarNames[pickVar(rng)]);
            ins.b = lit(pickLit(rng));
        }
        else if (r < 75)                         // READ, even address inside the process
        {
            ins.op = Op::Read;
            ins.target = kVarNames[pickVar(rng)];
            ins.address = 2 * pickSlot(rng);
        }
        else if (r < 90)                         // WRITE, even address inside the process
        {
            ins.op = Op::Write;
            ins.address = 2 * pickSlot(rng);
            ins.a = lit(pickLit(rng));
        }
        else                                     // SLEEP
        {
            ins.op = Op::Sleep;
            ins.a = lit(pickSleep(rng));
        }

        code.push_back(ins);
    }
    return code;
}
