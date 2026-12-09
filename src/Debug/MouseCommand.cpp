// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Debug/MouseCommand.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"

MouseCommand::MouseCommand() = default;

MouseCommand::~MouseCommand() = default;

int MouseCommand::order() const
{
    return 30;
}

std::string MouseCommand::name() const
{
    return "mouse";
}

std::string MouseCommand::category() const
{
    return "Peripheral/Input";
}

std::string MouseCommand::shortHelp() const
{
    return "mouse [all|1|2] - Inspect Commodore 1351 mouse state";
}

std::string MouseCommand::help() const
{
    return R"(mouse - Commodore 1351 mouse inspection commands

Usage:
    mouse               Dump all mouse configuration and state
    mouse all           Dump both control ports
    mouse 1             Dump mouse state for control port 1
    mouse 2             Dump mouse state for control port 2
    mouse help          Show this help page

Description:
    The 'mouse' command displays the current state of the
    Commodore 1351 mouse and host mouse configuration.

    Diagnostic information includes:
      - Mouse attachment and control port state
      - Active host mouse port
      - Mouse sensitivity
      - Fractional host movement
      - Internal 6-bit position counters
      - Raw POTX and POTY outputs
      - Digital control port output
      - Left and right mouse button state
      - Active-low fire and up signal levels

    Raw POTX and POTY outputs represent the current mouse
    position before SID potentiometer conversion.

Related commands:
    sid pot             Inspect latched SID POTX/POTY values
    cia 1 ports         Inspect CIA1 port and DDR state

Examples:
    mouse               Show all mouse information
    mouse 1             Inspect control port 1
    mouse 2             Inspect control port 2
    sid pot             Compare mouse output with SID state
)";
}

void MouseCommand::execute(
    MLMonitor& mon,
    const std::vector<std::string>& args)
{
    // Display command help.
    if (args.size() >= 2 && isHelp(args[1]))
    {
        std::cout << help();
        return;
    }

    // Reject unnecessary arguments.
    if (args.size() > 2)
    {
        std::cout << "Usage: mouse [all|1|2]\n";
        std::cout << "Try: mouse help\n";
        return;
    }

    int port = 0;

    if (args.size() == 2)
    {
        const std::string& subcmd = args[1];

        if (subcmd == "all")
        {
            port = 0;
        }
        else if (subcmd == "1")
        {
            port = 1;
        }
        else if (subcmd == "2")
        {
            port = 2;
        }
        else
        {
            std::cout
                << "Unknown mouse subcommand: "
                << subcmd << "\n";

            std::cout << "Try: mouse help\n";
            return;
        }
    }

    MLMonitorBackend* backend =
        mon.mlmonitorbackend();

    if (backend == nullptr)
    {
        std::cout
            << "Monitor backend is not attached.\n";

        return;
    }

    std::cout << backend->dumpMouseState(port);
}
