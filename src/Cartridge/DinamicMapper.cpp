// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/DinamicMapper.h"


#include "Cartridge.h"
#include "Cartridge/DinamicMapper.h"

DinamicMapper::DinamicMapper() :
    dinamicBank(0)
{
}

DinamicMapper::~DinamicMapper() = default;

void DinamicMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("DIN0");
    wrtr.writeU32(1); // version

    wrtr.writeU8(dinamicBank);

    wrtr.endChunk();
}

bool DinamicMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "DIN0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;

    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(dinamicBank))   { rdr.exitChunkPayload(chunk); return false; }

    if (dinamicBank > 0x0F)         { rdr.exitChunkPayload(chunk); return false; }

    rdr.exitChunkPayload(chunk);
    return true;
}

bool DinamicMapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    if (!loadIntoMemory(dinamicBank))
        return false;

    // Dinamic always operates in 8K cartridge mode.
    cart->setGameLine(true);
    cart->setExROMLine(false);

    return true;
}

void DinamicMapper::reset()
{
    if (!cart)
        return;

    // Restore the initial ROM bank.
    if (!loadIntoMemory(0))
        return;

    cart->setGameLine(true);
    cart->setExROMLine(false);
}

uint8_t DinamicMapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    // Only $DE00-$DE0F select ROM banks.
    // Other IO1 addresses have no banking effect.
    if (address >= 0xDE00 && address <= 0xDE0F)
    {
        const uint8_t bank = static_cast<uint8_t>(address & 0x0F);

        if (bank != dinamicBank)
            (void)loadIntoMemory(bank);
    }

    // Bank selection does not drive the data bus.
    return cart->sampleDataBus();
}

void DinamicMapper::write(uint16_t address, uint8_t value)
{
    // Dinamic bank selection is read-triggered.
    // Writes have no effect.
    (void)address;
    (void)value;
}

bool DinamicMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart || bank > 0x0F)
        return false;

    const Cartridge::chipSection* selectedSection = nullptr;

    // Validate the requested bank before modifying
    // the currently mapped ROM.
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

    if (!selectedSection)
        return false;

    cart->clearCartridge(cartLocation::LO);

    for (size_t i = 0; i < 0x2000; ++i)
        cart->writeCartridge(static_cast<uint16_t>(i), selectedSection->data[i], cartLocation::LO);

    // Update the selected bank only after successful mapping.
    dinamicBank = bank;

    return true;
}

bool DinamicMapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}
