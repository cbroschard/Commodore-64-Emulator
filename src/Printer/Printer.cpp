// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "IEC/IECBus.h"
#include "Printer/Printer.h"
#include <stdexcept>

Printer::Printer(
    int deviceNumber,
    int paperWidth,
    int paperHeight) :

    output(paperWidth, paperHeight),
    online(true),
    iecAtnLow(false),
    iecClkLow(false),
    iecDataLow(false),
    receiveState(IECReceiveState::Idle),
    iecElapsedTime(0.0),
    attentionActive(false),
    attentionAddressReceived(false),
    endOfInformation(false)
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

    resetIECReceiver();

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

const PrinterCharset& Printer::getCharset() const
{
    return charset;
}

bool Printer::isROMLoaded() const
{
    return charset.isLoaded();
}

void Printer::resetIECReceiver()
{
    receiveState = IECReceiveState::Idle;

    iecElapsedTime = 0.0;

    attentionActive = false;
    attentionAddressReceived = false;
    endOfInformation = false;

    shiftReg = 0;
    bitsProcessed = 0;

    listening = false;
    talking = false;

    currentSecondaryAddress = 0xFF;

    peripheralAssertData(false);
    peripheralAssertClk(false);
}

void Printer::beginAttention()
{
    attentionActive = true;
    attentionAddressReceived = false;

    endOfInformation = false;

    shiftReg = 0;
    bitsProcessed = 0;

    iecElapsedTime = 0.0;

    receiveState = IECReceiveState::AttentionDelay;

    // Acknowledge ATN and release CLK.
    peripheralAssertClk(false);
    peripheralAssertData(true);
}

void Printer::endAttention()
{
    attentionActive = false;

    if (!listening)
    {
        receiveState = IECReceiveState::Idle;

        peripheralAssertData(false);
        peripheralAssertClk(false);
    }
}

bool Printer::processIECCommand(uint8_t command)
{
    // UNLISTEN
    if (command == 0x3F)
    {
        listening = false;

        currentSecondaryAddress = 0xFF;

        return true;
    }

    // UNTALK
    if (command == 0x5F)
    {
        talking = false;

        return true;
    }

    // LISTEN command ($20-$3E)
    if ((command & 0xE0) == 0x20)
    {
        const int address = command & 0x1F;

        attentionAddressReceived = true;

        listening = (address == getDeviceNumber());

        talking = false;

        currentSecondaryAddress = 0xFF;

        // Only acknowledge our own device address.
        return listening;
    }

    // TALK command ($40-$5E)
    if ((command & 0xE0) == 0x40)
    {
        attentionAddressReceived = true;

        listening = false;
        talking = false;

        // MPS-803 does not transmit printer data.
        return false;
    }

    // Secondary address ($60-$6F)
    if ((command & 0xF0) == 0x60)
    {
        if (!listening)
            return false;

        onSecondaryAddress(command & 0x0F);

        return true;
    }

    // OPEN channel ($F0-$FF)
    if ((command & 0xF0) == 0xF0)
    {
        if (!listening)
            return false;

        onSecondaryAddress(command & 0x0F);

        return true;
    }

    // CLOSE channel ($E0-$EF)
    if ((command & 0xF0) == 0xE0)
    {
        if (!listening)
            return false;

        currentSecondaryAddress = 0xFF;

        return true;
    }

    return false;
}

bool Printer::processReceivedByte(uint8_t value)
{
    if (attentionActive)
        return processIECCommand(value);

    if (!listening || !online)
        return false;

    // Pass raw PETSCII or graphics data to
    // the model-specific printer implementation.
    receiveByte(value);

    return true;
}

void Printer::tick(double elapsedMicroseconds)
{
    if (!iecBus)
        return;

    // Read resolved electrical bus levels.
    iecAtnLow = !iecBus->readAtnLine();
    iecClkLow = !iecBus->readClkLine();
    iecDataLow = !iecBus->readDataLine();

    if (!online)
    {
        resetIECReceiver();
        return;
    }

    // Detect entry into the attention phase.
    if (iecAtnLow && !attentionActive)
    {
        beginAttention();
        return;
    }

    // Detect the end of the attention phase.
    if (!iecAtnLow && attentionActive)
        endAttention();

    iecElapsedTime += elapsedMicroseconds;

    switch (receiveState)
    {
        case IECReceiveState::Idle:
            break;

        case IECReceiveState::AttentionDelay:
        {
            if (iecElapsedTime >= ATN_SETTLE_TIME)
            {
                receiveState = IECReceiveState::WaitClockLow;
                iecElapsedTime = 0.0;
            }

            break;
        }

        case IECReceiveState::WaitClockLow:
        {
            if (iecClkLow)
                receiveState = IECReceiveState::WaitClockRelease;

            break;
        }

        case IECReceiveState::WaitClockRelease:
        {
            if (!iecClkLow)
            {
                shiftReg = 0;
                bitsProcessed = 0;

                endOfInformation = false;

                iecElapsedTime = 0.0;

                receiveState = IECReceiveState::ReadyForData;

                // Listener ready for data.
                peripheralAssertData(false);
            }

            break;
        }

        case IECReceiveState::ReadyForData:
        {
            if (iecClkLow)
            {
                // Talker is beginning the first bit.
                receiveState = IECReceiveState::ReceiveBit;
            }
            else if (!attentionActive && !iecDataLow &&
                     iecElapsedTime >= EOI_TIMEOUT)
            {
                // Talker is signaling EOI.
                endOfInformation = true;

                iecElapsedTime = 0.0;

                receiveState = IECReceiveState::EOIResponse;

                peripheralAssertData(true);
            }
            else if (iecDataLow)
            {
                // Another listener is not ready.
                iecElapsedTime = 0.0;
            }

            break;
        }

        case IECReceiveState::EOIResponse:
        {
            if (iecElapsedTime >= EOI_RESPONSE_TIME)
            {
                receiveState = IECReceiveState::WaitAfterEOI;
                peripheralAssertData(false);
            }

            break;
        }

        case IECReceiveState::WaitAfterEOI:
        {
            if (iecClkLow)
                receiveState = IECReceiveState::ReceiveBit;

            break;
        }

        case IECReceiveState::ReceiveBit:
        {
            // A released CLK indicates valid data.
            if (!iecClkLow)
            {
                // IEC transmits least-significant bit first.
                if (!iecDataLow)
                {
                    shiftReg |= static_cast<uint8_t>(
                        1u << bitsProcessed);
                }

                ++bitsProcessed;

                receiveState = IECReceiveState::WaitBitEnd;
            }

            break;
        }

        case IECReceiveState::WaitBitEnd:
        {
            if (iecClkLow)
            {
                if (bitsProcessed == 8)
                {
                    const uint8_t value = shiftReg;

                    shiftReg = 0;
                    bitsProcessed = 0;

                    if (processReceivedByte(value))
                    {
                        receiveState = IECReceiveState::WaitClockRelease;

                        // Acknowledge completed byte.
                        peripheralAssertData(true);
                    }
                    else
                    {
                        receiveState = IECReceiveState::Ignore;
                        peripheralAssertData(false);
                    }
                }
                else
                    receiveState = IECReceiveState::ReceiveBit;
            }

            break;
        }

        case IECReceiveState::Ignore:
        {
            // Wait for the next attention sequence.
            break;
        }
    }
}

PrinterOutput& Printer::getOutput()
{
    return output;
}

const PrinterOutput& Printer::getOutput() const
{
    return output;
}
