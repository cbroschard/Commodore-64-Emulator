// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/RossMapper.h"

RossMapper::RossMapper() :
    selectedBank(0),
    disabled(false)
{
}

RossMapper::~RossMapper() = default;

void RossMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("ROS0");
    wrtr.writeU32(1); // version

    wrtr.writeBool(disabled);
    wrtr.writeU8(selectedBank);

    wrtr.endChunk();
}

bool RossMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "ROS0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;

    if (!rdr.readU32(ver))
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    if (ver != 1)
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    if (!rdr.readBool(disabled))
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    if (!rdr.readU8(selectedBank))
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    if (selectedBank > 1)
    {
        rdr.exitChunkPayload(chunk);
        return false;
    }

    rdr.exitChunkPayload(chunk);
    return true;
}

bool RossMapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    // Restore the selected ROM bank without
    // changing the cartridge's enabled state.
    if (!loadIntoMemory(selectedBank))
        return false;

    cart->setGameLine(disabled);
    cart->setExROMLine(disabled);

    return true;
}

void RossMapper::reset()
{
    if (!cart)
        return;

    selectedBank = 0;
    disabled = false;

    if (!loadIntoMemory(selectedBank))
        return;

    // Restore standard 16K cartridge mapping.
    cart->setGameLine(false);
    cart->setExROMLine(false);
}

uint8_t RossMapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    // Reading IO1 selects bank 1 on a 32K cartridge.
    // The address is mirrored across the entire IO1 range.
    if (address >= 0xDE00 && address <= 0xDEFF)
    {
        if (cart->getCartridgeSize() == 32)
            (void)loadIntoMemory(1);
    }

    // Reading IO2 disables the cartridge.
    else if (address >= 0xDF00 && address <= 0xDFFF)
    {
        disabled = true;

        cart->setGameLine(true);
        cart->setExROMLine(true);
    }

    // Ross does not drive the data bus during IO reads.
    return cart->sampleDataBus();
}

void RossMapper::write(uint16_t address, uint8_t value)
{
    // Ross banking and disabling are read-triggered.
    // Writes have no effect.
    (void)address;
    (void)value;
}

bool RossMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart || bank > 1)
        return false;

    const Cartridge::chipSection* combined = nullptr;
    const Cartridge::chipSection* low = nullptr;
    const Cartridge::chipSection* high = nullptr;

    // Locate the requested bank before modifying
    // the currently mapped ROM.
    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber != bank)
            continue;

        if (section.loadAddress == CART_LO_START && section.data.size() == 0x4000)
            combined = &section;
        else if (section.loadAddress == CART_LO_START && section.data.size() == 0x2000)
            low = &section;
        else if (section.loadAddress == CART_HI_START && section.data.size() == 0x2000)
            high = &section;
    }

    // A complete Ross bank requires both ROM windows.
    if (!combined && (!low || !high))
        return false;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);

    if (combined)
    {
        // Standard Ross CRT layout:
        // one 16K CHIP section per bank.
        for (size_t i = 0; i < 0x2000; ++i)
        {
            cart->writeCartridge(static_cast<uint16_t>(i), combined->data[i], cartLocation::LO);
            cart->writeCartridge(static_cast<uint16_t>(i), combined->data[i + 0x2000], cartLocation::HI);
        }
    }
    else
    {
        // Also support separate 8K ROML and ROMH
        // sections belonging to the same bank.
        for (size_t i = 0; i < 0x2000; ++i)
        {
            cart->writeCartridge(static_cast<uint16_t>(i), low->data[i], cartLocation::LO);
            cart->writeCartridge(static_cast<uint16_t>(i), high->data[i], cartLocation::HI);
        }
    }

    selectedBank = bank;

    // Bank selection must not re-enable a disabled
    // cartridge or modify GAME/EXROM.
    return true;
}

bool RossMapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}
