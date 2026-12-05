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
    online(true),
    iecAtnLow(false),
    iecClkLow(false),
    iecDataLow(false)
{
    if (deviceNumber != 4 && deviceNumber != 5)
        throw std::invalid_argument("Printer device number must be 4 or 5!");

    setDeviceNumber(deviceNumber);
}

Printer::~Printer() = default;

void Printer::reset()
{
    online = true;

    // Reset IEC protocol state.
    listening = false;
    talking = false;

    shiftReg = 0;
    bitsProcessed = 0;

    currentSecondaryAddress = 0xFF;

    currentDriveBusState = IECDriveBusState::IDLE;

    // Release all electrical output signals.
    peripheralAssertClk(false);
    peripheralAssertData(false);
    peripheralAssertAtn(false);
    peripheralAssertSrq(false);

    // Preserve previously printed output.
}

void Printer::atnChanged(bool asserted)
{
    iecAtnLow = asserted;
}

void Printer::clkChanged(bool asserted)
{
    iecClkLow = asserted;
}

void Printer::dataChanged(bool asserted)
{
    iecDataLow = asserted;
}

void Printer::onListen()
{
    listening = online;
    talking = false;

    shiftReg = 0;
    bitsProcessed = 0;
}

void Printer::onUnListen()
{
    listening = false;

    shiftReg = 0;
    bitsProcessed = 0;

    currentSecondaryAddress = 0xFF;

    peripheralAssertData(false);
}

void Printer::onTalk()
{
    // MPS-803 is a listener-only peripheral.
    talking = false;
}

void Printer::onUnTalk()
{
    talking = false;
}

void Printer::onSecondaryAddress(uint8_t sa)
{
    if (listening)
        currentSecondaryAddress = sa & 0x0F;
}

bool Printer::getAtnLineLow() const
{
    return assertAtn;
}

bool Printer::getClkLineLow() const
{
    return assertClk;
}

bool Printer::getDataLineLow() const
{
    return assertData;
}

bool Printer::getSRQAsserted() const
{
    return false;
}

bool Printer::isSRQAsserted() const
{
    return false;
}

void Printer::setSRQAsserted(bool state)
{
    // MPS-803 does not drive SRQ.
    (void)state;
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
