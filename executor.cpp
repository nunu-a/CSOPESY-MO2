#include "executor.h"

#include <algorithm>

namespace
{
    std::uint16_t clampU16(std::int64_t v)
    {
        return static_cast<std::uint16_t>(std::clamp<std::int64_t>(v, 0, 65535));
    }

    // True if the instruction reads or writes the symbol table (page 0)
    bool touchesVariables(const Instruction& ins)
    {
        return !ins.target.empty() || ins.a.isVar || ins.b.isVar;
    }

    // Returns false and fills r if the page holding vaddr is not resident
    bool requireResident(const ProcessMemory& pm, std::uint32_t vaddr, ExecResult& r)
    {
        const Translation t = pm.translate(vaddr);
        if (t.status == Translation::Status::Hit)
            return true;

        if (t.status == Translation::Status::PageFault)
        {
            r.status = ExecResult::Status::PageFault;
            r.page = t.page;
        }
        else
        {
            r.status = ExecResult::Status::Violation;
            r.address = vaddr;
        }
        return false;
    }

    // Variables live in page 0. An undeclared variable reads as 0.
    std::uint16_t readVar(const ProcessMemory& pm, const MemoryManager& mm, const std::string& name)
    {
        if (!pm.hasVariable(name))
            return 0;
        return mm.readU16(pm.translate(pm.variableAddress(name)).physAddr);
    }

    // Writing to an undeclared variable declares it. A full symbol table ignores the write.
    void writeVar(ProcessMemory& pm, MemoryManager& mm, const std::string& name, std::uint16_t value)
    {
        if (!pm.declareVariable(name))
            return;
        mm.writeU16(pm.translate(pm.variableAddress(name)).physAddr, value);
    }

    std::uint16_t valueOf(const ProcessMemory& pm, const MemoryManager& mm, const Operand& o)
    {
        return o.isVar ? readVar(pm, mm, o.name) : clampU16(o.literal);
    }
}

ExecResult executeInstruction(const Instruction& ins, ProcessMemory& pm,
                              MemoryManager& mm, const std::string& processName)
{
    ExecResult r;
    const bool isMemoryOp = (ins.op == Op::Read || ins.op == Op::Write);

    // 1. A bad address is a violation, whatever is resident
    if (isMemoryOp && pm.translate(ins.address).status == Translation::Status::Violation)
    {
        r.status = ExecResult::Status::Violation;
        r.address = ins.address;
        return r;
    }

    // 2. Every page the instruction touches must be resident before anything changes
    if (touchesVariables(ins) && !requireResident(pm, 0, r))
        return r;
    if (isMemoryOp && !requireResident(pm, ins.address, r))
        return r;

    // 3. Everything needed is resident, so run the instruction
    switch (ins.op)
    {
    case Op::Print:
        if (!ins.printHasArgs)
            r.output = "Hello world from " + processName + "!";
        else if (ins.printHasVar)
            r.output = ins.text + std::to_string(readVar(pm, mm, ins.a.name));
        else
            r.output = ins.text;
        break;

    case Op::Declare:
        writeVar(pm, mm, ins.target, valueOf(pm, mm, ins.a));
        break;

    case Op::Add:
        writeVar(pm, mm, ins.target,
            clampU16(static_cast<std::int64_t>(valueOf(pm, mm, ins.a)) + valueOf(pm, mm, ins.b)));
        break;

    case Op::Subtract:
        writeVar(pm, mm, ins.target,
            clampU16(static_cast<std::int64_t>(valueOf(pm, mm, ins.a)) - valueOf(pm, mm, ins.b)));
        break;

    case Op::Sleep:
        r.status = ExecResult::Status::Sleep;
        r.ticks = ins.a.literal;
        return r;

    case Op::Read:
        writeVar(pm, mm, ins.target, mm.readU16(pm.translate(ins.address).physAddr));
        break;

    case Op::Write:
        mm.writeU16(pm.translate(ins.address).physAddr, valueOf(pm, mm, ins.a));
        break;
    }

    return r;
}
