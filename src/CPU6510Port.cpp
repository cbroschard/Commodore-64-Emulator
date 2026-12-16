// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cstring>
#include "Cassette.h"
#include "CPU6510Port.h"
#include "PLA.h"

CPU6510Port::CPU6510Port() :
    cass(nullptr),
    pla(nullptr)
{
    reset();
}

CPU6510Port::~CPU6510Port() = default;

void CPU6510Port::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("CPUP");
    wrtr.writeU32(1); // version

    wrtr.writeU8(dataDirectionRegister);
    wrtr.writeU8(outputLatch);
    wrtr.writeBool(cassetteSenseLow);

    wrtr.endChunk();
}

bool CPU6510Port::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "CPUP", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))                  { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                           { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(dataDirectionRegister)) { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(outputLatch))           { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(cassetteSenseLow))    { rdr.exitChunkPayload(chunk); return false; }

    rdr.exitChunkPayload(chunk);

    // Restore all externally visible effects of $0000/$0001.
    applySideEffects();

    return true;
}

void CPU6510Port::reset()
{
    dataDirectionRegister = 0x2F;
    outputLatch = 0x37;
    cassetteSenseLow = false;

    // Synchronize memory banking and cassette motor state.
    applySideEffects();
}

uint8_t CPU6510Port::readDDR() const
{
    return dataDirectionRegister;
}

uint8_t CPU6510Port::readPort() const
{
    // Output pins reflect the output latch.
    const uint8_t outputs = static_cast<uint8_t>(outputLatch & dataDirectionRegister);

    // Input pins default to high.
    uint8_t inputs = static_cast<uint8_t>(~dataDirectionRegister);

    // Cassette sense affects bit 4 when configured as an input.
    if ((dataDirectionRegister & 0x10) == 0)
    {
        if (cassetteSenseLow)
            inputs &= static_cast<uint8_t>(~0x10);
    }

    // Preserve existing behavior for bits 6 and 7.
    inputs |= 0xC0;

    return static_cast<uint8_t>(outputs | inputs);
}

void CPU6510Port::writeDDR(uint8_t value)
{
    dataDirectionRegister = value;
    applySideEffects();
}

void CPU6510Port::writePort(uint8_t value)
{
    outputLatch = value;
    applySideEffects();
}

void CPU6510Port::setCassetteSenseLow(bool low)
{
    cassetteSenseLow = low;
}

uint8_t CPU6510Port::getEffectivePort() const
{
    return computeEffectivePort();
}

uint8_t CPU6510Port::computeEffectivePort() const
{
    const uint8_t invDDR =
        static_cast<uint8_t>(~dataDirectionRegister);

    return static_cast<uint8_t>(
        (outputLatch & dataDirectionRegister) | invDDR);
}

void CPU6510Port::applySideEffects()
{
    const uint8_t effective = computeEffectivePort();

    // Bit 5 low => cassette motor ON.
    const bool motorOn = (effective & 0x20) == 0;

    if (cass)
    {
        if (motorOn)
            cass->startMotor();
        else
            cass->stopMotor();
    }

    // Bits 0-2 control the C64 memory configuration.
    if (pla)
        pla->updateMemoryControlRegister(effective & 0x07);
}
