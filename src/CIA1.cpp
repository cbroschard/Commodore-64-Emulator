// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Bus.h"
#include "CIA1.h"
#include "CPU.h"
#include <cstring>
#include <sstream>
#include <stdexcept>
#include "Cassette.h"
#include "ControlPort/ControlPort.h"
#include "IRQLine.h"
#include "Input/Keyboard.h"
#include "Vic.h"

CIA1::CIA1() :
    bus(nullptr),
    cass(nullptr),
    controlPort1(nullptr),
    controlPort2(nullptr),
    IRQ(nullptr),
    keyb(nullptr),
    vic(nullptr),
    prevPB4High(true)
{
    setMode(VideoMode::NTSC);
}

CIA1::~CIA1() = default;

void CIA1::saveState(StateWriter& wrtr) const
{
    // CIA1 = "Core" and Registers
    wrtr.beginChunk("CIA1");
    wrtr.writeU32(1); // version

    // Base save
    saveBaseState(wrtr);

    // CIA1-specific state
    wrtr.writeU8(portAValue);
    wrtr.writeU8(rowState);
    wrtr.writeU8(activeRow);
    wrtr.writeI32(rowIndex);

    // End the chunk for CIA1
    wrtr.endChunk();

    // Write CI1X chunk for runtime statue
    wrtr.beginChunk("CI1X");
    wrtr.writeU32(4); // version

    // Base runtime state
    saveBaseRuntimeState(wrtr);

    // Dump current cassette state
    wrtr.writeBool(prevReadLevel);
    wrtr.writeBool(cassetteReadLineLevel);
    wrtr.writeBool(gateWasOpenPrev);

    // Dump PB4
    wrtr.writeBool(prevPB4High);

    // End the chunk
    wrtr.endChunk();
}

bool CIA1::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "CIA1", 4) == 0)
    {
        rdr.enterChunkPayload(chunk);

        uint32_t ver = 0;
        if (!rdr.readU32(ver))                                          { rdr.exitChunkPayload(chunk); return false; }
        if (ver != 1)                                                   { rdr.exitChunkPayload(chunk); return false; }

        // Load base state
        if (!loadBaseState(rdr))                                        { rdr.exitChunkPayload(chunk); return false; }

        // CIA1-specific state
        if (!rdr.readU8(portAValue))                                    { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(rowState))                                      { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(activeRow))                                     { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readI32(rowIndex))                                     { rdr.exitChunkPayload(chunk); return false; }

        // End chunk
        rdr.exitChunkPayload(chunk);
        return true;
    }

    if (std::memcmp(chunk.tag, "CI1X", 4) == 0)
    {
        rdr.enterChunkPayload(chunk);

        uint32_t ver = 0;
        if (!rdr.readU32(ver))                                          { rdr.exitChunkPayload(chunk); return false; }
        if (ver < 1 || ver > 4)                                         { rdr.exitChunkPayload(chunk); return false; }

        if (!loadBaseRuntimeState(rdr, ver >= 3, ver >= 4))             { rdr.exitChunkPayload(chunk); return false; }

        // Load current cassette state
        if (!rdr.readBool(prevReadLevel))                               { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readBool(cassetteReadLineLevel))                       { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readBool(gateWasOpenPrev))                             { rdr.exitChunkPayload(chunk); return false; }

        if (ver >= 2)
        {
            if (!rdr.readBool(prevPB4High))                             { rdr.exitChunkPayload(chunk); return false; }
        }
        else
        {
            prevPB4High = true;
        }

        rdr.exitChunkPayload(chunk);

        postLoadState();

        // Restore control port output signals
        portAOutputChanged(getPortAOutput());
        portBOutputChanged(getPortBOutput());

        return true;
    }

    // Unknown chunk
    return false;
}

void CIA1::reset()
{
    CIA6526::reset();

    // Synchronize control port output signals
    portAOutputChanged(getPortAOutput());
    portBOutputChanged(getPortBOutput());

    portAValue = 0;
    rowState = 0xFF;  // inputs float high
    activeRow = 0;
    rowIndex = 0;

    // Update the cassette
    prevReadLevel = true;
    cassetteReadLineLevel = true;
    gateWasOpenPrev = false;

    // Light Pen Latch
    prevPB4High = true;

    if (cass && cass->isCassetteLoaded())
        prevReadLevel = cass->getData(); // sample actual line level
    else
        prevReadLevel = true; // default pulled-up

    // Clear all IRQ's
    if (IRQ) IRQ->clearIRQ(IRQLine::CIA1);
}

int CIA1::getSelectedPotPort() const
{
    const uint8_t portAOut = getPortAOutput();
    const uint8_t select = portAOut & 0xC0;

    switch (select)
    {
        case 0x40:
            return 0; // Physical control port 1

        case 0x80:
            return 1; // Physical control port 2

        default:
            return -1;
    }
}

uint8_t CIA1::readPortA()
{
    uint8_t pin = 0xFF;

    // Keyboard rows selected by PRB
    if (keyb)
    {
        for (int r = 0; r < 8; ++r)
        {
            if ((getPortBOutput() & (1u << r)) == 0)
                pin &= keyb->readRow(r);
        }
    }

    // Physical control port 2
    if (controlPort2)
        pin &= controlPort2->readDigital();

    // Preserve existing cassette SENSE behavior
    const bool senseLow = bus ? bus->getCassetteSenseLow() : false;

    if (senseLow)
        pin &= static_cast<uint8_t>(~0x10);

    // Merge with output latch
    uint8_t v = static_cast<uint8_t>(getPortAOutput() & pin);

    portAValue = v;

    return v;
}

uint8_t CIA1::readPortB()
{
    uint8_t pa = getPortAOutput();

    // Calculate active keyboard rows
    if (pa == 0xFF)
        rowState = 0xFF;
    else
    {
        uint8_t combinedRowState = 0xFF;

        for (uint8_t i = 0; i < 8; i++)
        {
            if ((pa & (1 << i)) == 0 && keyb)
                combinedRowState &= keyb->readRow(i);
        }

        rowState = combinedRowState;
    }

    // Physical control port 1
    if (controlPort1)
        rowState &= controlPort1->readDigital();

    // Combine Port B and external signals
    return getPortBOutput() & rowState;
}

void CIA1::portAOutputChanged(uint8_t)
{
    // CIA1 Port A connects to physical Control Port 2.
    if (controlPort2)
        controlPort2->portChanged(getPortALatch(), getPortADDR());
}

void CIA1::portBOutputChanged(uint8_t)
{
    // CIA1 Port B connects to physical Control Port 1.
    if (controlPort1)
        controlPort1->portChanged(getPortBLatch(), getPortBDDR());
}

void CIA1::postTimerUpdates(uint32_t cyclesElapsed)
{
    // Cassette handler (FLAG falling-edge detection)
    for (uint32_t i = 0; i < cyclesElapsed; ++i)
    {
        const bool motorOn  = bus ? bus->isCassetteMotorOn() : (cass ? cass->motorOn() : false);
        const bool senseLow = bus ? bus->getCassetteSenseLow() : false;
        const bool allow    = motorOn && senseLow;

        if (allow && !gateWasOpenPrev)
            prevReadLevel = true; // prime so the next low becomes a falling edge

        gateWasOpenPrev = allow;

        if (allow && cass)
        {
            // Advance tape by one CPU cycle and sample READ
            cass->tick();
            const bool level = cass->getData(); // true = high (idle), false = low (pulse)
            cassetteReadLineLevel = level;

            if (prevReadLevel && !level)
                triggerInterrupt(INTERRUPT_FLAG_LINE);

            // Remember for next cycle (only when gate open)
            prevReadLevel = level;
        }
        else
        {
            // Gate closed or no device: line is pulled up; DO NOT touch prevReadLevel
            cassetteReadLineLevel = true;
        }

        // Light pen latch
        updateLightPenInput();
    }
}

void CIA1::irqLineChanged(bool active)
{
    if (!IRQ) return;
    if (active)
        IRQ->raiseIRQ(IRQLine::CIA1);
    else
        IRQ->clearIRQ(IRQLine::CIA1);
}

TraceManager::Stamp CIA1::makeCIAStamp() const
{
    TraceManager* traceMgrInstance = getTraceManager();

    if (!traceMgrInstance)
        return TraceManager::Stamp{};

    return traceMgrInstance->makeStamp(getCPU() ? getCPU()->getTotalCycles() : 0, vic ? vic->getCurrentRaster() : 0, vic ? vic->getRasterDot() : 0);
}

void CIA1::updateLightPenInput(uint8_t sampleEndDot)
{
    // The VIC-II scheduler now determines the actual
    // latch position when the pending trigger expires.
    (void)sampleEndDot;

    const uint8_t pin = readPortB();
    const bool pb4High = (pin & 0x10) != 0;

    if (vic)
    {
        // Always forward the resolved PB4 signal level.
        vic->setLightPenInputLevel(pb4High);

        // Schedule a delayed trigger on a falling edge.
        if (prevPB4High && !pb4High)
            vic->scheduleLightPenTrigger();
    }

    // Preserve the previous sampled level.
    prevPB4High = pb4High;
}

void CIA1::synchronizeLightPenInput()
{
    // Resolve PB4 using the restored CIA output state,
    // keyboard matrix and attached control port device.
    const uint8_t pin = readPortB();
    const bool pb4High = (pin & 0x10) != 0;

    // Establish the current electrical baseline without
    // generating a synthetic falling-edge event.
    prevPB4High = pb4High;

    if (vic)
        vic->setLightPenInputLevel(pb4High);
}

std::string CIA1::dumpRegisters(const std::string& group) const
{
    std::stringstream out;

    // First dump the generic 6526 registers from the base class.
    out << CIA6526::dumpRegisters(group);

    // Then append CIA1/C64-specific details.
    if (group == "port" || group == "all")
    {
        const bool senseLow  = bus ? bus->getCassetteSenseLow() : false;
        const bool motorOn   = bus ? bus->isCassetteMotorOn() : false;
        const bool readLevel = cassetteReadLineLevel;

        out << "\nCIA1 C64-Specific Lines\n\n";

        out << "Cassette SENSE / PA4       = "
            << (senseLow ? "Low" : "High")
            << "  (CIA sees bit as "
            << (senseLow ? "0" : "1") << ")\n";

        out << "Cassette READ line         = "
            << (readLevel ? "High" : "Low") << "\n";

        out << "6510 $0001 motor           = "
            << (motorOn ? "ON" : "OFF")
            << "  (bit5 effective = "
            << (motorOn ? "0" : "1") << ")\n";

        out << "Light Pen / PB4           = "
            << (prevPB4High ? "High" : "Low")
            << "\n";
    }

    return out.str();
}
