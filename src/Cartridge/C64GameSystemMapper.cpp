// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/C64GameSystemMapper.h"

C64GameSystemMapper::C64GameSystemMapper() :
    selectedBank(0)
{

}

C64GameSystemMapper::~C64GameSystemMapper() = default;

void C64GameSystemMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("CGS0");
    wrtr.writeU32(1); // version

    wrtr.writeU8(selectedBank);

    wrtr.endChunk();
}

bool C64GameSystemMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "CGS0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(selectedBank))  { rdr.exitChunkPayload(chunk); return false; }

    selectedBank &= 0x3F;

    rdr.exitChunkPayload(chunk);
    return true;
}

void C64GameSystemMapper::reset()
{
    if (!cart)
        return;

    loadIntoMemory(0);
}

uint8_t C64GameSystemMapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    if (address >= 0xDE00 && address <= 0xDEFF)
    {
        const uint8_t bank = static_cast<uint8_t>(address & 0x3F);

        if (bank != selectedBank)
            loadIntoMemory(bank);
    }

    return cart->sampleDataBus();
}

void C64GameSystemMapper::write(uint16_t address, uint8_t value)
{
    (void)value;

    if (!cart)
        return;

    if (address >= 0xDE00 && address <= 0xDEFF)
    {
        const uint8_t bank = static_cast<uint8_t>(address & 0x3F);

        if (bank != selectedBank)
            loadIntoMemory(bank);
    }
}

bool C64GameSystemMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart || bank > 0x3F)
        return false;

    const Cartridge::chipSection* selectedSection = nullptr;

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber != bank)
            continue;

        if (section.loadAddress != CART_LO_START)
            continue;

        if (section.data.size() != 0x2000)
            continue;

        selectedSection = &section;
        break;
    }

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);

    // Unpopulated banks remain filled with $FF.
    if (selectedSection)
    {
        for (size_t i = 0; i < 0x2000; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), selectedSection->data[i], cartLocation::LO);
    }

    selectedBank = bank;

    // Permanent 8K cartridge configuration.
    cart->setGameLine(true);
    cart->setExROMLine(false);

    return true;
}

bool C64GameSystemMapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    return loadIntoMemory(selectedBank);
}

bool C64GameSystemMapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}
