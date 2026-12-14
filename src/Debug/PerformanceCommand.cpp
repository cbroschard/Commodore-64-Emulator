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
    perf                 Display performance statistics
    perf reset           Reset performance statistics
    perf profile         Display component profiling results
    perf profile start   Enable component profiling
    perf profile stop    Disable component profiling
    perf profile reset   Clear component profiling statistics
    perf help            Display this help page

Description:
    Displays runtime emulation performance measurements,
    including frame rate, CPU cycle throughput, emulation
    speed, frame execution time and audio buffer health.

Component Profiling:
    Measures sampled execution costs for individual
    emulator components.

    Components are ranked by their measured execution cost.

    Profiling is disabled by default.

    Starting the profiler preserves existing measurements.
    Use 'perf profile reset' to begin a new benchmark.

    Stopping the profiler retains collected measurements.

Examples:
    perf
    perf reset
    perf profile reset
    perf profile start
    perf profile stop
    perf profile

)";
}

void PerformanceCommand::execute(MLMonitor& mon, const std::vector<std::string>& args)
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

    if (args.size() >= 2 && args[1] == "profile")
    {
        if (args.size() == 2)
        {
            std::cout << backend->dumpPerformanceProfiler();
            return;
        }

        if (args.size() == 3)
        {
            const std::string& action = args[2];

            if (action == "start")
            {
                if (backend->startPerformanceProfiler())
                    std::cout << "Performance profiler started.\n";
                else
                    std::cout << "Unable to start profiler.\n";

                return;
            }

            if (action == "stop")
            {
                if (backend->stopPerformanceProfiler())
                    std::cout << "Performance profiler stopped.\n";
                else
                    std::cout << "Unable to stop profiler.\n";

                return;
            }

            if (action == "reset")
            {
                if (backend->resetPerformanceProfiler())
                    std::cout << "Performance profiler reset.\n";
                else
                    std::cout << "Unable to reset profiler.\n";

                return;
            }
        }

        std::cout
            << "Usage: perf profile [start|stop|reset]\n";

        return;
    }

    std::cout << "Usage: perf [reset|profile|help]\n";
}
