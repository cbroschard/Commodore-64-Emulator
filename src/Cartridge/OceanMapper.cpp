// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <set>
#include <cstring>
#include "Cartridge.h"
#include "Cartridge/OceanMapper.h"

OceanMapper::OceanMapper() :
    builtLists(false),
    sel(0)
{

}

OceanMapper::~OceanMapper() = default;

void OceanMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("OCN0");
    wrtr.writeU32(1); // version
    wrtr.writeU8(sel);   // logical Ocean bank
    wrtr.endChunk();
}

bool OceanMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "OCN0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(sel))           { rdr.exitChunkPayload(chunk); return false; }
    sel &= 0x3F;

    // Force rebuild of derived lists
    builtLists = false;
    banks.clear();

    rdr.exitChunkPayload(chunk);
    return true;
}

bool OceanMapper::applyMappingAfterLoad()
{
    builtLists = false;
    banks.clear();
    return mapSelectedBank();
}

void OceanMapper::buildBankList()
{
    if (builtLists || !cart)
        return;

    std::set<uint16_t> bankSet;

    for (const auto& s : cart->getChipSections())
    {
        if (s.chipType != 0)
            continue;

        if (s.data.size() != 0x2000)
            continue;

        if (s.loadAddress == CART_LO_START || s.loadAddress == CART_HI_START)
            bankSet.insert(s.bankNumber);
    }

    banks.assign(bankSet.begin(), bankSet.end());
    builtLists = true;
}

bool OceanMapper::mapSelectedBank()
{
    if (!cart)
        return false;

    buildBankList();

    const uint16_t logicalBank = sel & 0x3F;

    const Cartridge::chipSection* selectedSection = nullptr;

    // Locate the selected physical ROM bank.
    for (const auto& s : cart->getChipSections())
    {
        if (s.chipType != 0)
            continue;

        if (s.bankNumber != logicalBank)
            continue;

        if (s.data.size() != 0x2000)
            continue;

        if (s.loadAddress != CART_LO_START && s.loadAddress != CART_HI_START)
            continue;

        selectedSection = &s;
        break;
    }

    if (!selectedSection)
        return false;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);

    // Map the selected bank into both ROM windows.
    // GAME/EXROM determine which windows are visible.
    for (size_t i = 0; i < 0x2000; ++i)
    {
        const uint8_t value = selectedSection->data[i];

        cart->writeCartridge(static_cast<uint16_t>(i), value, cartLocation::LO);
        cart->writeCartridge(static_cast<uint16_t>(i), value, cartLocation::HI);
    }

    return true;
}

void OceanMapper::reset()
{
    builtLists = false;
    banks.clear();

    sel = 0;

    if (cart)
        cart->setCurrentBank(0);
}

uint8_t OceanMapper::read(uint16_t address)
{
    (void)address;
    return cart ? cart->sampleDataBus() : 0xFF;
}

void OceanMapper::write(uint16_t address, uint8_t value)
{
    if (!cart)
        return;

    if (address >= 0xDE00 && address <= 0xDEFF)
        cart->setCurrentBank(value & 0x3F);
}

bool OceanMapper::loadIntoMemory(uint8_t bank)
{
    sel = bank & 0x3F;
    return mapSelectedBank();
}

bool OceanMapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}
