// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iostream>
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"
#include "Debug/PerformanceCommand.h"

PerformanceCommand::PerformanceCommand() = default;

PerformanceCommand::~PerformanceCommand() = default;

int PerformanceCommand::order() const
{
    return 1;
}

std::string PerformanceCommand::name() const
{
    return "perf";
}

std::string PerformanceCommand::category() const
{
    return "Diagnostics";
}

std::string PerformanceCommand::shortHelp() const
{
    return "perf - Display or reset emulation performance statistics";
}

std::string PerformanceCommand::help() const
{
    return R"(perf - Emulation performance diagnostics

Usage:
    perf          Display performance statistics
    perf reset    Reset performance statistics
    perf help     Display this help page

Description:
    Displays runtime emulation performance measurements,
    including frame rate, CPU cycle throughput, emulation
    speed, frame processing time, audio buffer occupancy,
    and audio catch-up activity.

    Performance statistics are collected during active
    emulation and exclude paused monitor iterations.

    Use 'perf reset' before running a benchmark to isolate
    measurements for a specific game or application.

Examples:
    perf
    perf reset

)";
}

void PerformanceCommand::execute(
    MLMonitor& mon,
    const std::vector<std::string>& args)
{
    if (args.size() == 2 && isHelp(args[1]))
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

    if (args.size() == 1)
    {
        std::cout << backend->dumpPerformanceStats();
        return;
    }

    if (args.size() == 2 && args[1] == "reset")
    {
        if (backend->resetPerformanceStats())
            std::cout << "Performance statistics reset.\n";
        else
            std::cout << "Unable to reset performance statistics.\n";

        return;
    }

    std::cout << "Usage: perf [reset|help]\n";
}
