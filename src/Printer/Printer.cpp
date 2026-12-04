// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/Printer.h"
#include <stdexcept>

Printer::Printer(int deviceNumber) :
    online(true)
{
    if (deviceNumber != 4 && deviceNumber != 5)
        throw std::invalid_argument("Printer device number must be 4 or 5!");

    setDeviceNumber(deviceNumber);
}

Printer::~Printer() = default;

void Printer::reset()
{
    online = true;

    // Preserve previously printed output.
}

void Printer::receiveByte(uint8_t value)
{
    if (!online)
        return;

    printBuffer.push_back(value);
}

const std::vector<uint8_t>& Printer::getPrintBuffer() const
{
    return printBuffer;
}

void Printer::clearPrintBuffer()
{
    printBuffer.clear();
}

bool Printer::hasPrintData() const
{
    return !printBuffer.empty();
}

void Printer::setOnline(bool enabled)
{
    online = enabled;
}

bool Printer::isOnline() const
{
    return online;
}
