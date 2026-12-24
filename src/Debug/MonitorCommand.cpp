// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Debug/CommandUtils.h"
#include "Debug/MonitorCommand.h"

MonitorCommand::MonitorCommand() = default;

MonitorCommand::~MonitorCommand() = default;

uint16_t MonitorCommand::parseAddress(const std::string& s)
{
    return ::parseAddress(s);
}

bool MonitorCommand::isHelp(const std::string& s) const
{
        return (s == "help" || s == "h" || s == "?" ||
                s == "-help" || s == "--help");
}
