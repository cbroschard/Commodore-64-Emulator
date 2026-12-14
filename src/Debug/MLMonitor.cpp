// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cctype>
#include <iomanip>
#include <map>
#include "Debug/AssembleCommand.h"
#include "Debug/BreakpointCommand.h"
#include "Debug/CartridgeCommand.h"
#include "Debug/CIACommand.h"
#include "Debug/CPUCommand.h"
#include "Debug/DisassembleCommand.h"
#include "Debug/DriveCommand.h"
#include "Debug/ExportDisassemblyCommand.h"
#include "Debug/GoCommand.h"
#include "Debug/HistoryCommand.h"
#include "Debug/IECCommand.h"
#include "Debug/IEEE488BusCommand.h"
#include "Debug/IRQCommand.h"
#include "Debug/LightPenCommand.h"
#include "Debug/MemoryDumpCommand.h"
#include "Debug/MemoryEditCommand.h"
#include "Debug/MemoryEditDirectCommand.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"
#include "Debug/MouseCommand.h"
#include "Debug/NextCommand.h"
#include "Debug/OpenBusCommand.h"
#include "Debug/PerformanceCommand.h"
#include "Debug/PLACommand.h"
#include "Debug/PrinterCommand.h"
#include "Debug/ResetCommand.h"
#include "Debug/REUCommand.h"
#include "Debug/SIDCommand.h"
#include "Debug/StepCommand.h"
#include "Debug/SwiftLinkCommand.h"
#include "Debug/TapeCommand.h"
#include "Debug/TraceCommand.h"
#include "Debug/Turbo232Command.h"
#include "Debug/UserPortCommand.h"
#include "Debug/VICCommand.h"
#include "Debug/WatchCommand.h"
#include "Debug/MonitorCommand.h"

MLMonitor::MLMonitor() :
    monbackend(nullptr),
    running(false),
    outputFileEnabled(false),
    vicCycleBreakpointEnabled(false),
    vicCycleBreakpointRaster(-1),
    vicCycleBreakpointCycle(-1)
{
    // Register all commands
    registerCommand(std::make_unique<AssembleCommand>());
    registerCommand(std::make_unique<BreakpointCommand>());
    registerCommand(std::make_unique<CartridgeCommand>());
    registerCommand(std::make_unique<CIACommand>());
    registerCommand(std::make_unique<CPUCommand>());
    registerCommand(std::make_unique<DisassembleCommand>());
    registerCommand(std::make_unique<DriveCommand>());
    registerCommand(std::make_unique<ExportDisassemblyCommand>());
    registerCommand(std::make_unique<GoCommand>());
    registerCommand(std::make_unique<HistoryCommand>());
    registerCommand(std::make_unique<IECCommand>());
    registerCommand(std::make_unique<IEEE488BusCommand>());
    registerCommand(std::make_unique<IRQCommand>());
    registerCommand(std::make_unique<LightPenCommand>());
    registerCommand(std::make_unique<MemoryDumpCommand>());
    registerCommand(std::make_unique<MemoryEditCommand>());
    registerCommand(std::make_unique<MemoryEditDirectCommand>());
    registerCommand(std::make_unique<MouseCommand>());
    registerCommand(std::make_unique<NextCommand>());
    registerCommand(std::make_unique<OpenBusCommand>());
    registerCommand(std::make_unique<PerformanceCommand>());
    registerCommand(std::make_unique<PLACommand>());
    registerCommand(std::make_unique<PrinterCommand>());
    registerCommand(std::make_unique<ResetCommand>());
    registerCommand(std::make_unique<REUCommand>());
    registerCommand(std::make_unique<SIDCommand>());
    registerCommand(std::make_unique<StepCommand>());
    registerCommand(std::make_unique<SwiftLinkCommand>());
    registerCommand(std::make_unique<TapeCommand>());
    registerCommand(std::make_unique<TraceCommand>());
    registerCommand(std::make_unique<Turbo232Command>());
    registerCommand(std::make_unique<UserPortCommand>());
    registerCommand(std::make_unique<VICCommand>());
    registerCommand(std::make_unique<WatchCommand>());
}

MLMonitor::~MLMonitor()
{
    if (outputFile.is_open())
        outputFile.close();
}

std::string MLMonitor::executeAndCapture(const std::string& cmdLine)
{
    std::ostringstream buffer;

    const auto oldFlags = std::cout.flags();
    const auto oldFill = std::cout.fill();
    const auto oldPrecision = std::cout.precision();

    auto* oldBuffer = std::cout.rdbuf(buffer.rdbuf());

    try
    {
        handleCommand(cmdLine);
    }
    catch (const std::exception& ex)
    {
        std::cout << "Error executing command: "
                  << ex.what()
                  << "\n";
    }
    catch (...)
    {
        std::cout
            << "Error executing command: unknown exception\n";
    }

    std::cout.rdbuf(oldBuffer);

    std::cout.flags(oldFlags);
    std::cout.fill(oldFill);
    std::cout.precision(oldPrecision);

    const std::string out = buffer.str();

    writeOutputFileBlock(cmdLine, out);

    return out;
}

void MLMonitor::enterMonitor()
{
    resetDisassemblyPosition();
    running = true;
}

void MLMonitor::leaveMonitor()
{
    resetDisassemblyPosition();
    running = false;
}

std::string MLMonitor::getPrompt() const
{
    auto asmIt = commands.find("a");
    if (asmIt != commands.end())
    {
        if (auto* ac = dynamic_cast<AssembleCommand*>(asmIt->second.get()))
        {
            if (ac->isInteractiveActive())
                return ac->currentPrompt();
        }
    }

    return "> ";
}

void MLMonitor::queueAsyncLine(const std::string& s)
{
    std::lock_guard<std::mutex> lock(asyncMutex);
    asyncLines.push_back(s);
}

std::vector<std::string> MLMonitor::drainAsyncLines()
{
    std::lock_guard<std::mutex> lock(asyncMutex);
    std::vector<std::string> out;
    out.swap(asyncLines);
    return out;
}

void MLMonitor::attachTraceManagerInstance(TraceManager* tm)
{
    auto it = commands.find("trace");
    if (it != commands.end())
    {
        if (auto* tc = dynamic_cast<TraceCommand*>(it->second.get()))
            tc->attachTraceManagerInstance(tm);
    }
}

void MLMonitor::clearBreakpoint(uint16_t bp)
{
    auto record = breakpoints.find(bp);
    if (record != breakpoints.end())
        breakpoints.erase(record);
}

void MLMonitor::listBreakpoints() const
{
    std::vector<uint16_t> sortedBreakpoints(
        breakpoints.begin(),
        breakpoints.end());

    std::sort(
        sortedBreakpoints.begin(),
        sortedBreakpoints.end());

    int index = 0;

    for (uint16_t address : sortedBreakpoints)
    {
        std::cout
            << "[" << index++ << "]  $"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << address
            << std::dec
            << std::nouppercase
            << std::right
            << std::setfill(' ')
            << "\n";
    }
}

void MLMonitor::addWriteWatch(uint16_t address)
{
    if (!monbackend)
    {
        std::cout << "Monitor backend not attached.\n";
        return;
    }

    uint8_t value = monbackend->readRAM(address);
    writeWatches[address] = value;
    std::cout << "Watchpoint set at $" << std::hex << std::setw(4) << std::setfill('0') << address
              << " (initial value = $" << std::setw(2) << static_cast<int>(value) << ")\n";
}

void MLMonitor::clearWriteWatch(uint16_t address)
{
    if (writeWatches.erase(address))
        std::cout << "Watchpoint cleared at $" << std::hex << std::setw(4) << std::setfill('0') << address << "\n";
    else
        std::cout << "No watchpoint found at $" << std::hex << std::setw(4) << std::setfill('0') << address << "\n";
}

void MLMonitor::clearAllWriteWatches()
{
    for (auto it = writeWatches.begin(); it != writeWatches.end(); )
    {
        uint16_t address = it->first;
        std::cout << "Watchpoint cleared at $"
                  << std::hex << std::setw(4) << std::setfill('0')
                  << address << "\n";

        it = writeWatches.erase(it); // erase returns next valid iterator
    }

    std::cout << "All writeWatches cleared.\n";
}

void MLMonitor::listWriteWatches() const
{
    std::vector<std::pair<uint16_t, uint8_t>> sortedWatches(
        writeWatches.begin(),
        writeWatches.end());

    std::sort(
        sortedWatches.begin(),
        sortedWatches.end(),
        [](const auto& a, const auto& b)
        {
            return a.first < b.first;
        });

    int index = 0;

    for (const auto& [address, value] : sortedWatches)
    {
        std::cout
            << "[" << index++ << "]  $"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << address
            << " (last value=$"
            << std::setw(2)
            << static_cast<int>(value)
            << ")"
            << std::dec
            << std::nouppercase
            << std::right
            << std::setfill(' ')
            << "\n";
    }
}

bool MLMonitor::checkWatchWrite(uint16_t address, uint8_t newVal)
{
    auto it = writeWatches.find(address);
    if (it != writeWatches.end())
    {
        if (it->second != newVal)
        {
            uint8_t oldVal = it->second;
            it->second = newVal;

            std::ostringstream oss;
            oss << ">>> Watchpoint hit at $"
                << std::hex << std::setw(4) << std::setfill('0') << address
                << ": old=$" << std::setw(2) << static_cast<int>(oldVal)
                << " new=$" << std::setw(2) << static_cast<int>(newVal);

            queueAsyncLine(oss.str());
            return true;
        }
    }
    return false;
}

void MLMonitor::addReadWatch(uint16_t address)
{
    readWatches.insert(address);
    std::cout << "Read watchpoint set at $" << std::hex << std::setw(4) << std::setfill('0') << address << "\n";
}

void MLMonitor::clearReadWatch(uint16_t address)
{
    if (readWatches.erase(address))
        std::cout << "Read watchpoint cleared at $" << std::hex << std::setw(4) << std::setfill('0') << address << "\n";
    else
        std::cout << "No read watchpoint found at $" << std::hex << std::setw(4) << std::setfill('0') << address << "\n";
}

void MLMonitor::clearAllReadWatches()
{
    for (auto it = readWatches.begin(); it != readWatches.end(); )
    {
        uint16_t addr = *it;
        std::cout << "Read watchpoint cleared at $" << std::hex << std::setw(4) << std::setfill('0') << addr << "\n";
        it = readWatches.erase(it);
    }
    std::cout << "All read watchpoints cleared.\n";
}

std::vector<uint16_t> MLMonitor::getWriteWatchAddresses() const
{
    std::vector<uint16_t> out;
    out.reserve(writeWatches.size());
    for (const auto& kv : writeWatches) out.push_back(kv.first);
    return out;
}

void MLMonitor::listReadWatches() const
{
    std::vector<uint16_t> sortedAddresses(
        readWatches.begin(),
        readWatches.end());

    std::sort(
        sortedAddresses.begin(),
        sortedAddresses.end());

    int index = 0;

    for (uint16_t address : sortedAddresses)
    {
        std::cout
            << "[" << index++ << "]  $"
            << std::hex
            << std::uppercase
            << std::setw(4)
            << std::setfill('0')
            << address
            << std::dec
            << std::nouppercase
            << std::right
            << std::setfill(' ')
            << "\n";
    }
}

bool MLMonitor::checkWatchRead(uint16_t address, uint8_t value)
{
    if (readWatches.find(address) != readWatches.end())
    {
        std::ostringstream oss;
        oss << ">>> Read watchpoint hit at $"
            << std::hex << std::setw(4) << std::setfill('0') << address
            << " (value=$" << std::setw(2) << static_cast<int>(value) << ")";

        queueAsyncLine(oss.str());
        return true;
    }
    return false;
}

std::vector<uint16_t> MLMonitor::getReadWatchAddresses() const
{
    return std::vector<uint16_t>(readWatches.begin(), readWatches.end());
}

bool MLMonitor::isRasterWaitLoop(uint16_t pc, uint8_t& targetRaster)
{
    if (!monbackend)
        return false;

    uint8_t opcode = monbackend->getOpCode(pc);

    // Case 1: CMP #imm / BNE (or BEQ) after LDA $D012
    if (opcode == 0xD0 || opcode == 0xF0)  // BNE or BEQ
    {
        uint8_t ldaOp = monbackend->getOpCode(pc - 5);
        uint8_t ldaLo = monbackend->getOpCode(pc - 4);
        uint8_t ldaHi = monbackend->getOpCode(pc - 3);
        uint8_t cmpOp = monbackend->getOpCode(pc - 2);
        uint8_t imm   = monbackend->getOpCode(pc - 1);

        if (ldaOp == 0xAD && ldaLo == 0x12 && ldaHi == 0xD0 && cmpOp == 0xC9)
        {
            targetRaster = imm;
            return true;
        }
    }

    // Case 2: LDY #imm / CPY $D012 / BNE (or BEQ)
    if (opcode == 0xD0 || opcode == 0xF0)
    {
        const uint8_t ldyOp = monbackend->getOpCode(static_cast<uint16_t>(pc - 5));
        const uint8_t imm = monbackend->getOpCode(static_cast<uint16_t>(pc - 4));
        const uint8_t cpyOp = monbackend->getOpCode(static_cast<uint16_t>(pc - 3));
        const uint8_t cpyLo = monbackend->getOpCode(static_cast<uint16_t>(pc - 2));
        const uint8_t cpyHi = monbackend->getOpCode(static_cast<uint16_t>(pc - 1));

        if (ldyOp == 0xA0 && cpyOp == 0xCC && cpyLo == 0x12 && cpyHi == 0xD0)
        {
            targetRaster = imm;
            return true;
        }
    }

    return false;
}

void MLMonitor::handleCommand(const std::string& line)
{
    // If the assembler command is in interactive mode, every submitted line
    // belongs to the assembler until it exits on blank line or ".".
    auto asmIt = commands.find("a");

    if (asmIt != commands.end())
    {
        if (auto* ac =
                dynamic_cast<AssembleCommand*>(asmIt->second.get()))
        {
            if (ac->isInteractiveActive())
            {
                ac->handleInteractiveLine(*this, line);
                return;
            }
        }
    }

    std::istringstream iss(line);

    std::string cmd;
    iss >> cmd;

    // Blank command outside interactive assembler mode does nothing.
    if (cmd.empty())
        return;

    // Normalize the command name to lowercase.
    std::transform(
        cmd.begin(),
        cmd.end(),
        cmd.begin(),
        [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        }
    );

    if (cmd == "exit" || cmd == "q" || cmd == "quit")
    {
        leaveMonitor();
        return;
    }

    std::vector<std::string> args;
    args.push_back(cmd);

    std::string token;

    while (iss >> token)
        args.push_back(token);

    if (cmd == "out" || cmd == "capture")
    {
        handleOutputFileCommand(args);
        return;
    }

    if (cmd == "help" || cmd == "h" || cmd == "?")
    {
        // help <command>
        // h <command>
        // ? <command>
        if (args.size() >= 2)
        {
            std::string topic = args[1];

            std::transform(
                topic.begin(),
                topic.end(),
                topic.begin(),
                [](unsigned char c)
                {
                    return static_cast<char>(std::tolower(c));
                }
            );

            auto it = commands.find(topic);

            if (it != commands.end())
            {
                const std::string txt = it->second->help();

                std::cout << txt;

                if (!txt.empty() && txt.back() != '\n')
                    std::cout << "\n";
            }
            else
            {
                std::cout
                    << "Unknown command: "
                    << topic
                    << "\n";
            }

            return;
        }

        // Plain help / h / ?
        //
        // Keep the command objects here instead of storing only their
        // short-help strings. That allows order() to control display order.
        std::map<
            std::string,
            std::vector<const MonitorCommand*>
        > grouped;

        for (const auto& [commandName, command] : commands)
        {
            grouped[command->category()].push_back(
                command.get()
            );
        }

        // Sort the commands inside each category by order().
        // Use name() as a stable secondary sort when two commands have
        // the same order value.
        for (auto& [category, categoryCommands] : grouped)
        {
            std::sort(
                categoryCommands.begin(),
                categoryCommands.end(),
                [](const MonitorCommand* left,
                   const MonitorCommand* right)
                {
                    if (left->order() != right->order())
                    {
                        return
                            left->order() <
                            right->order();
                    }

                    return left->name() < right->name();
                }
            );
        }

        std::cout << "Available commands:\n";

        constexpr std::size_t commandWidth   = 42;
        constexpr std::size_t totalWidth     = 140;
        constexpr std::size_t leftIndent     = 4;
        constexpr std::size_t separatorWidth = 3; // " - "

        constexpr std::size_t descriptionWidth =
            totalWidth -
            leftIndent -
            commandWidth -
            separatorWidth;

        for (const auto& [category, categoryCommands] : grouped)
        {
            std::cout
                << "  "
                << category
                << ":\n";

            for (const MonitorCommand* command : categoryCommands)
            {
                const std::string helpLine =
                    command->shortHelp();

                const std::size_t separator =
                    helpLine.find(" - ");

                // Fall back to the original text if the command's short-help
                // string does not follow "syntax - description".
                if (separator == std::string::npos)
                {
                    std::cout
                        << "    "
                        << helpLine
                        << "\n";

                    continue;
                }

                const std::string commandSyntax =
                    helpLine.substr(0, separator);

                const std::string description =
                    helpLine.substr(separator + 3);

                std::size_t offset = 0;
                bool firstLine = true;

                // Always print at least one line, even if the description is
                // empty.
                do
                {
                    std::size_t length =
                        std::min(
                            descriptionWidth,
                            description.size() - offset
                        );

                    // When more text remains, prefer wrapping at the final
                    // space that fits on this line.
                    if (offset + length < description.size())
                    {
                        const std::size_t searchEnd =
                            offset + length;

                        const std::size_t wrapPosition =
                            description.rfind(
                                ' ',
                                searchEnd
                            );

                        if (wrapPosition != std::string::npos &&
                            wrapPosition >= offset)
                        {
                            length =
                                wrapPosition - offset;
                        }
                    }

                    if (firstLine)
                    {
                        std::cout
                            << "    "
                            << std::left
                            << std::setw(
                                static_cast<int>(
                                    commandWidth
                                )
                            )
                            << commandSyntax
                            << " - ";
                    }
                    else
                    {
                        std::cout
                            << std::string(
                                leftIndent +
                                commandWidth +
                                separatorWidth,
                                ' '
                            );
                    }

                    std::cout
                        << description.substr(
                            offset,
                            length
                        )
                        << "\n";

                    offset += length;

                    // Skip spaces at the beginning of the wrapped line.
                    while (offset < description.size() &&
                           description[offset] == ' ')
                    {
                        ++offset;
                    }

                    firstLine = false;
                }
                while (offset < description.size());
            }
        }

        return;
    }

    auto it = commands.find(cmd);

    if (it != commands.end())
    {
        it->second->execute(*this, args);
    }
    else
    {
        std::cout
            << "Unknown command: "
            << cmd
            << "\n";
    }
}

void MLMonitor::registerCommand(std::unique_ptr<MonitorCommand> cmd)
{
    commands[cmd->name()] = std::move(cmd);
}

void MLMonitor::writeOutputFileBlock(const std::string& cmdLine, const std::string& output)
{
    if (!outputFileEnabled || !outputFile.is_open())
        return;

    outputFile << "> " << cmdLine << "\n";

    if (!output.empty())
    {
        outputFile << output;

        if (output.back() != '\n')
            outputFile << "\n";
    }

    outputFile << "\n";
    outputFile.flush();
}

void MLMonitor::handleOutputFileCommand(const std::vector<std::string>& args)
{
    if (args.size() < 2)
    {
        std::cout <<
            "Usage:\n"
            "  out on <file>\n"
            "  out off\n"
            "  out status\n";
        return;
    }

    std::string sub = args[1];
    std::transform(sub.begin(), sub.end(), sub.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (sub == "on")
    {
        std::string path = "mlmonitor_output.txt";

        if (args.size() >= 3)
            path = args[2];

        // Close previous file if one is already open.
        if (outputFile.is_open())
            outputFile.close();

        outputFile.open(path, std::ios::out | std::ios::app);

        if (!outputFile.is_open())
        {
            outputFileEnabled = false;
            outputFilePath.clear();
            std::cout << "Unable to open output file: " << path << "\n";
            return;
        }

        outputFileEnabled = true;
        outputFilePath = path;

        std::cout << "Monitor output file enabled: " << outputFilePath << "\n";
        return;
    }

    if (sub == "off")
    {
        if (outputFile.is_open())
            outputFile.close();

        outputFileEnabled = false;

        std::cout << "Monitor output file disabled";

        if (!outputFilePath.empty())
            std::cout << ": " << outputFilePath;

        std::cout << "\n";
        return;
    }

    if (sub == "status")
    {
        if (outputFileEnabled && outputFile.is_open())
            std::cout << "Monitor output file is ON: " << outputFilePath << "\n";
        else
            std::cout << "Monitor output file is OFF\n";

        return;
    }

    std::cout << "Unknown out command: " << sub << "\n";
}

void MLMonitor::resetDisassemblyPosition()
{
    auto it = commands.find("d");

    if (it == commands.end())
        return;

    if (auto* dc = dynamic_cast<DisassembleCommand*>(it->second.get()))
        dc->resetPosition();
}

bool MLMonitor::setVicCycleBreakpoint(int raster, int cycle)
{
    if (!monbackend)
        return false;

    auto* vic = monbackend->getVic();
    if (!vic)
        return false;

    if (raster < 0 || raster >= vic->getMaxRasterLinesForDebug())
        return false;

    if (cycle < 0 || cycle >= vic->getCyclesPerLineForDebug())
        return false;

    vicCycleBreakpointRaster = raster;
    vicCycleBreakpointCycle = cycle;
    vicCycleBreakpointEnabled = true;

    return true;
}

void MLMonitor::clearVicCycleBreakpoint()
{
    vicCycleBreakpointEnabled = false;
    vicCycleBreakpointRaster = -1;
    vicCycleBreakpointCycle = -1;
}

bool MLMonitor::hasVicCycleBreakpoint() const
{
    return vicCycleBreakpointEnabled;
}

bool MLMonitor::checkVicCycleBreakpoint()
{
    if (!vicCycleBreakpointEnabled || !monbackend)
        return false;

    auto* vic = monbackend->getVic();
    if (!vic)
        return false;

    if (static_cast<int>(vic->getCurrentRaster()) != vicCycleBreakpointRaster)
        return false;

    if (vic->getCurrentCycleForDebug() != vicCycleBreakpointCycle)
        return false;

    const int hitRaster = vicCycleBreakpointRaster;
    const int hitCycle = vicCycleBreakpointCycle;

    vicCycleBreakpointEnabled = false;
    vicCycleBreakpointRaster = -1;
    vicCycleBreakpointCycle = -1;

    std::ostringstream oss;
    oss << ">>> VIC cycle breakpoint hit at raster "
        << hitRaster
        << ", cycle "
        << hitCycle;

    queueAsyncLine(oss.str());

    return true;
}

int MLMonitor::getVicCycleBreakpointRaster() const
{
    return vicCycleBreakpointRaster;
}

int MLMonitor::getVicCycleBreakpointCycle() const
{
    return vicCycleBreakpointCycle;
}
