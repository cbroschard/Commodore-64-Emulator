// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <charconv>
#include <cstddef>
#include <system_error>

#include "Debug/PrinterCommand.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"

PrinterCommand::PrinterCommand() = default;

PrinterCommand::~PrinterCommand() = default;

int PrinterCommand::order() const
{
    return 1;
}

std::string PrinterCommand::name() const
{
    return "printer";
}

std::string PrinterCommand::category() const
{
    return "Peripheral/Printer";
}

std::string PrinterCommand::shortHelp() const
{
    return
        "printer - Show printer status, ROM, "
        "printhead, IEC and received data";
}

std::string PrinterCommand::help() const
{
    return R"(printer - Printer diagnostics

Usage:
    printer             Show printer summary
    printer status      Show printer status
    printer list        List attached printers
    printer rom         Show character ROM information
    printer head        Show printhead coordinates
    printer modes       Show active printing modes
    printer iec         Show IEC receiver state
    printer paper       Show virtual paper information
    printer buffer      Dump last 64 received bytes
    printer buffer <n>  Dump last n received bytes
    printer help        Show this help page

Notes:
    - Supports IEC printer devices 4 and 5.
    - Buffer offsets and byte values are hexadecimal.
    - The readable buffer column is ASCII-compatible.
    - All commands are read-only.

Examples:
    printer
    printer rom
    printer iec
    printer buffer 128
    printer paper
)";
}

void PrinterCommand::execute(MLMonitor& mon, const std::vector<std::string>& args)
{
    if (args.size() >= 2 && isHelp(args[1]))
    {
        std::cout << help();
        return;
    }

    MLMonitorBackend* backend = mon.mlmonitorbackend();

    if (!backend)
    {
        std::cout << "Monitor backend is not attached.\n";
        return;
    }

    const std::string subcmd = args.size() >= 2 ? args[1] : "status";

    if (subcmd != "buffer" && args.size() > 2)
    {
        std::cout << help();
        return;
    }

    if (subcmd == "status")
    {
        backend->dumpPrinterStatus();
        return;
    }

    if (subcmd == "list")
    {
        backend->dumpPrinterList();
        return;
    }

    if (subcmd == "rom")
    {
        backend->dumpPrinterROM();
        return;
    }

    if (subcmd == "head")
    {
        backend->dumpPrinterHead();
        return;
    }

    if (subcmd == "modes")
    {
        backend->dumpPrinterModes();
        return;
    }

    if (subcmd == "iec")
    {
        backend->dumpPrinterIEC();
        return;
    }

    if (subcmd == "paper")
    {
        backend->dumpPrinterPaper();
        return;
    }

    if (subcmd == "buffer")
    {
        if (args.size() > 3)
        {
            std::cout << "Usage: printer buffer [count]\n";
            return;
        }

        std::size_t count = 64;

        if (args.size() == 3)
        {
            const auto& value = args[2];
            const auto result = std::from_chars(value.data(), value.data() + value.size(), count, 10);

            if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || count == 0 || count > 65536)
            {
                std::cout << "Invalid byte count. " << "Enter a value from 1 to 65536.\n";
                return;
            }
        }

        backend->dumpPrinterBuffer(count);
        return;
    }

    std::cout << "Unknown printer subcommand: " << subcmd << '\n';
    std::cout << "Try: printer help\n";
}
