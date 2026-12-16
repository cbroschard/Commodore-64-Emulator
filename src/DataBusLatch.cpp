// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "DataBusLatch.h"

DataBusLatch::DataBusLatch() :
    latchedValue(0xFF),
    lastDriver(Driver::None),
    lastUpdateCycle(0),
    lastDrivenCycle{},
    maxObservedAge{}
{

}

DataBusLatch::~DataBusLatch() = default;

void DataBusLatch::reset()
{
    latchedValue    = 0xFF;
    lastDriver      = Driver::None;

    lastUpdateCycle = 0;

    for (int bit = 0; bit < 8; ++bit)
    {
        lastDrivenCycle[bit] = 0;
        maxObservedAge[bit] = 0;
    }
}

void DataBusLatch::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("OBUS");
    wrtr.writeU32(2); // version

    wrtr.writeU8(latchedValue);
    wrtr.writeU8(static_cast<uint8_t>(lastDriver));

    wrtr.writeU64(lastUpdateCycle);

    for (int bit = 0; bit < 8; ++bit)
    {
        wrtr.writeU64(lastDrivenCycle[bit]);
        wrtr.writeU64(maxObservedAge[bit]);
    }

    wrtr.endChunk();
}

bool DataBusLatch::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "OBUS", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    auto fail = [&]() -> bool
    {
        rdr.exitChunkPayload(chunk);
        return false;
    };

    uint32_t ver = 0;

    if (!rdr.readU32(ver))
        return fail();

    if (ver != 1 && ver != 2)
        return fail();

    // Deserialize into temporary variables.
    uint8_t value = 0;
    uint8_t driver = 0;

    uint64_t updateCycle = 0;
    uint64_t drivenCycles[8] = {};
    uint64_t observedAges[8] = {};

    if (!rdr.readU8(value))
        return fail();

    if (!rdr.readU8(driver))
        return fail();

    // Validate the driver enumeration.
    if (driver > static_cast<uint8_t>(Driver::VIC))
        return fail();

    // Version 2 includes diagnostic timing.
    if (ver >= 2)
    {
        if (!rdr.readU64(updateCycle))
            return fail();

        for (int bit = 0; bit < 8; ++bit)
        {
            if (!rdr.readU64(drivenCycles[bit]))
                return fail();

            if (!rdr.readU64(observedAges[bit]))
                return fail();
        }
    }

    // Commit validated state.
    latchedValue = value;
    lastDriver = static_cast<Driver>(driver);
    lastUpdateCycle = updateCycle;

    for (int bit = 0; bit < 8; ++bit)
    {
        lastDrivenCycle[bit] = drivenCycles[bit];
        maxObservedAge[bit] = observedAges[bit];
    }

    rdr.exitChunkPayload(chunk);

    return true;
}

void DataBusLatch::drive(uint8_t value, Driver driver, uint64_t cycle)
{
    drive(value, 0xFF, driver, cycle);
}

void DataBusLatch::drive(uint8_t value, uint8_t driveMask, Driver driver, uint64_t cycle)
{
    latchedValue = static_cast<uint8_t>((latchedValue & ~driveMask) | (value & driveMask));

    for (int bit = 0; bit < 8; ++bit)
    {
        const uint8_t mask = static_cast<uint8_t>(1u << bit);

        if ((driveMask & mask) == 0)
            continue;

         // This bit was physically driven now.
        lastDrivenCycle[bit] = cycle;
    }

    if (driveMask != 0)
    {
        lastDriver = driver;
        lastUpdateCycle = cycle;
    }
}

uint8_t DataBusLatch::sample() const
{
    return latchedValue;
}

uint8_t DataBusLatch::sample(uint64_t cycle)
{
    for (int bit = 0; bit < 8; ++bit)
    {
        if (cycle < lastDrivenCycle[bit])
            continue;

        const uint64_t age = cycle - lastDrivenCycle[bit];

        if (age > maxObservedAge[bit])
            maxObservedAge[bit] = age;
    }

    return latchedValue;
}

void DataBusLatch::clearDiagnostics()
{
    for (int bit = 0; bit < 8; ++bit)
        maxObservedAge[bit] = 0;
}

uint64_t DataBusLatch::getLastDrivenCycle(int bit) const
{
    if (bit < 0 || bit >= 8)
        return 0;

    return lastDrivenCycle[bit];
}

const char* DataBusLatch::driverToString(Driver driver)
{
    switch (driver)
    {
        case Driver::Cartridge: return "Cartridge";
        case Driver::CIA1:      return "CIA1";
        case Driver::CIA2:      return "CIA2";
        case Driver::CPU:       return "CPU";
        case Driver::Memory:    return "Memory";
        case Driver::REU:       return "REU";
        case Driver::SID:       return "SID";
        case Driver::VIC:       return "VIC";
        case Driver::None:
        default:
            return "None";
    }
}
