#include "command_parser.h"
#include "config.h"
#include "instruction.h"
#include "scheduler.h"
#include "utils.h"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace
{
    void printBanner()
    {
        std::cout << "Welcome to CSOPESY Emulator!\n";
        std::cout << "Developers: Azzam Alonto\n\n";
    }

    void clearConsole()
    {
        std::system("cls");
    }

    // Parses every instruction string. Prints the first error and returns false.
    bool parseAll(const std::vector<std::string>& texts, std::vector<Instruction>& out)
    {
        for (const std::string& text : texts)
        {
            Instruction ins;
            std::string error;
            if (!parseInstruction(text, ins, error))
            {
                std::cout << error << "\n";
                return false;
            }
            out.push_back(ins);
        }
        return true;
    }

    // Stays in the process screen until "exit"
    void runScreenSession(Scheduler& scheduler, const std::string& name)
    {
        clearConsole();

        std::string line;
        while (true)
        {
            std::cout << "root:\\> ";
            if (!std::getline(std::cin, line))
                return;

            const ParsedCommand cmd = parseCommand(line);
            if (cmd.kind == CommandKind::ProcessSmi)
            {
                std::cout << scheduler.processDetail(name);
            }
            else if (cmd.kind == CommandKind::Exit)
            {
                clearConsole();
                return;
            }
            else if (cmd.kind == CommandKind::Invalid)
            {
                if (!cmd.error.empty())
                    std::cout << cmd.error << "\n";
            }
            else
            {
                std::cout << "Unknown command.\n";
            }
        }
    }
}

int main()
{
    printBanner();

    std::unique_ptr<Scheduler> scheduler;   // Created by "initialize"
    std::string line;

    while (true)
    {
        std::cout << "root:\\> ";
        if (!std::getline(std::cin, line))
            break;

        const ParsedCommand cmd = parseCommand(line);

        if (cmd.kind == CommandKind::Invalid)
        {
            if (!cmd.error.empty())
                std::cout << cmd.error << "\n";
            continue;
        }
        if (cmd.kind == CommandKind::Exit)
            break;

        if (cmd.kind == CommandKind::Initialize)
        {
            Config config;
            std::vector<std::string> errors;
            if (!loadConfig("config.txt", config, errors))
            {
                std::cout << "Configuration error(s) in config.txt:\n";
                for (const std::string& e : errors)
                    std::cout << "  - " << e << "\n";
                return 1;                   // Restart after fixing config.txt
            }

            scheduler = std::make_unique<Scheduler>(config);
            if (!scheduler->start())
            {
                std::cout << "Could not open csopesy-backing-store.txt\n";
                return 1;
            }
            std::cout << "Emulator initialized.\n";
            continue;
        }

        // Every other command needs initialize first
        if (!scheduler)
        {
            std::cout << "Type 'initialize' first.\n";
            continue;
        }

        switch (cmd.kind)
        {
        case CommandKind::ScreenStart:
            if (scheduler->spawnRandom(cmd.name, static_cast<std::uint32_t>(cmd.memSize)))
                runScreenSession(*scheduler, cmd.name);
            else
                std::cout << "Process name already exists.\n";
            break;

        case CommandKind::ScreenCreate:
        {
            std::vector<Instruction> code;
            if (parseAll(cmd.instructions, code))
            {
                if (!scheduler->spawn(cmd.name, static_cast<std::uint32_t>(cmd.memSize), code))
                    std::cout << "Process name already exists.\n";
            }
            break;
        }

        case CommandKind::ScreenResume:
        {
            std::string message;
            if (scheduler->attach(cmd.name, message))
                runScreenSession(*scheduler, cmd.name);
            else
                std::cout << message;
            break;
        }

        case CommandKind::ScreenList:
            std::cout << scheduler->screenList();
            break;

        case CommandKind::SchedulerStart:
            scheduler->startGeneration();
            std::cout << "Dummy process generation started.\n";
            break;

        case CommandKind::SchedulerStop:
            scheduler->stopGeneration();
            std::cout << "Dummy process generation stopped.\n";
            break;

        case CommandKind::ProcessSmi:
            std::cout << scheduler->processSmi();
            break;

        case CommandKind::Vmstat:
            std::cout << scheduler->vmstat();
            break;

        case CommandKind::ReportUtil:
        {
            std::ofstream file("csopesy-log.txt");
            file << scheduler->screenList();
            std::cout << "Report generated at csopesy-log.txt!\n";
            break;
        }

        default:
            break;
        }
    }

    return 0;
}
