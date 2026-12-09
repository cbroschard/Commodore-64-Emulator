// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include "Debug/LightPenCommand.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"

namespace
{
    bool parseCoordinate(const std::string& text, int& value)
    {
        try
        {
            size_t consumed = 0;

            value = std::stoi(text, &consumed, 10);

            return consumed == text.size() && value >= 0;
        }
        catch (const std::exception&)
        {
            return false;
        }
    }
}

LightPenCommand::LightPenCommand() = default;

LightPenCommand::~LightPenCommand() = default;

int LightPenCommand::order() const
{
    return 2;
}

std::string LightPenCommand::name() const
{
    return "lightpen";
}

std::string LightPenCommand::category() const
{
    return "Peripheral/Input";
}

std::string LightPenCommand::shortHelp() const
{
    return "lightpen [command] - Inspect and control light pen state";
}

std::string LightPenCommand::help() const
{
    return R"(lightpen - Commodore 64 light pen diagnostic commands

Usage:
    lightpen             Display complete light pen state
    lightpen status      Display complete light pen state
    lightpen attach      Attach light pen to control port 1
    lightpen detach      Detach light pen
    lightpen pos X Y     Set target raster coordinates
    lightpen press       Simulate pressing the light pen
    lightpen release     Release the light pen
    lightpen help        Show this help page

Description:
    The 'lightpen' command displays and controls the
    emulated Commodore 64 light pen.

    Diagnostic information includes:
      - Light pen attachment and control port state
      - Light pen button state
      - Target raster coordinates
      - Digital control port output
      - Active-low light pen signal
      - CIA1 PB4 sampled signal level
      - Current VIC-II raster position
      - VIC-II latched light pen coordinates
      - Light pen frame latch state
      - Light pen interrupt status and enable state

    Coordinates are decimal raster coordinates.
    Valid coordinate ranges depend on the active
    PAL or NTSC video timing configuration.

    The press command arms the light pen. The VIC-II
    must reach the target raster position before
    the light pen can generate its signal.

    Attaching the light pen replaces any existing
    peripheral attached to control port 1.

Related commands:
    mouse               Inspect mouse and control port state
    cia 1 ports         Inspect CIA1 port and DDR state
    vic                 Inspect VIC-II state

Examples:
    lightpen attach     Attach light pen
    lightpen pos 240 150
    lightpen press      Arm the light pen
    lightpen status     Inspect current state
    lightpen release    Release the light pen
    lightpen detach     Detach light pen
)";
}

void LightPenCommand::execute(MLMonitor& mon, const std::vector<std::string>& args)
{
    // Display command help.
    if (args.size() >= 2 && isHelp(args[1]))
    {
        std::cout << help();
        return;
    }

    // Retrieve the monitor backend.
    MLMonitorBackend* backend = mon.mlmonitorbackend();

    if (backend == nullptr)
    {
        std::cout << "Monitor backend is not attached.\n";
        return;
    }

    // Default command displays the light pen state.
    if (args.size() <= 1)
    {
        std::cout << backend->dumpLightPenState();
        return;
    }

    std::string subcmd = args[1];

    std::transform(subcmd.begin(), subcmd.end(), subcmd.begin(), [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });

    // Display light pen state.
    if (subcmd == "status" && args.size() == 2)
    {
        std::cout << backend->dumpLightPenState();
        return;
    }

    // Attach light pen.
    if (subcmd == "attach" && args.size() == 2)
    {
        if (backend->lightPenSetAttached(true))
            std::cout << "Light pen attached to control port 1.\n";
        else
            std::cout << "Unable to attach light pen.\n";

        return;
    }

    // Detach light pen.
    if (subcmd == "detach" && args.size() == 2)
    {
        if (backend->lightPenSetAttached(false))
            std::cout << "Light pen detached.\n";
        else
            std::cout << "Unable to detach light pen.\n";

        return;
    }

    // Set target raster coordinates.
    if (subcmd == "pos")
    {
        if (args.size() != 4)
        {
            std::cout << "Usage: lightpen pos X Y\n";
            std::cout << "Try: lightpen help\n";
            return;
        }

        int x = 0;
        int y = 0;

        if (!parseCoordinate(args[2], x) ||
            !parseCoordinate(args[3], y))
        {
            std::cout << "Invalid raster coordinates.\n";
            return;
        }

        if (!backend->lightPenSetPosition(x, y))
        {
            std::cout << "Unable to set light pen position.\n" << "Check attachment and raster bounds.\n";
            return;
        }

        std::cout << "Light pen target position set to (" << x << ", " << y << ").\n";
        return;
    }

    // Press light pen.
    if (subcmd == "press" && args.size() == 2)
    {
        if (backend->lightPenSetPressed(true))
            std::cout << "Light pen pressed.\n";
        else
            std::cout << "Light pen is not attached.\n";

        return;
    }

    // Release light pen.
    if (subcmd == "release" && args.size() == 2)
    {
        if (backend->lightPenSetPressed(false))
            std::cout << "Light pen released.\n";
        else
            std::cout << "Light pen is not attached.\n";

        return;
    }

    // Unknown command or invalid arguments.
    std::cout << "Invalid light pen subcommand or arguments: " << subcmd << "\n";
    std::cout << "Try: lightpen help\n";
}
