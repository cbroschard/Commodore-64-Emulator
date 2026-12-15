// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/SuperZaxxonMapper.h"

SuperZaxxonMapper::SuperZaxxonMapper() :
    currentBank(0)
{

}

SuperZaxxonMapper::~SuperZaxxonMapper() = default;

void SuperZaxxonMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("SZX0");
    wrtr.writeU32(1); // version
    wrtr.writeU8(currentBank);
    wrtr.endChunk();
}

bool SuperZaxxonMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "SZX0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(currentBank))   { rdr.exitChunkPayload(chunk); return false; }

    currentBank &= 0x01;

    rdr.exitChunkPayload(chunk);
    return true;
}

void SuperZaxxonMapper::reset()
{
    if (!cart)
        return;

    loadIntoMemory(0);
}

uint8_t SuperZaxxonMapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    // Reading ROML selects the corresponding ROMH bank.
    if (address >= 0x8000 && address <= 0x9FFF)
        currentBank = (address & 0x1000) ? 1 : 0;

    return peek(address);
}

void SuperZaxxonMapper::write(uint16_t address, uint8_t value)
{
     // No writable registers on Super Zaxxon
    (void)address;
    (void)value;
}

uint8_t SuperZaxxonMapper::peek(uint16_t address) const
{
    if (!cart)
        return 0xFF;

    if (address >= 0x8000 && address <= 0x9FFF)
    {
        for (const auto& section : cart->getChipSections())
        {
            if (section.loadAddress != CART_LO_START)
                continue;

            if (section.bankNumber != 0)
                continue;

            size_t offset =
                static_cast<size_t>(address - 0x8000);

            // Mirror a physical 4K ROM across the 8K window.
            if (section.data.size() == 0x1000)
                offset &= 0x0FFF;
            else if (section.data.size() != 0x2000)
                continue;

            return section.data[offset];
        }
    }
    else if (address >= 0xA000 && address <= 0xBFFF)
    {
        const size_t offset = static_cast<size_t>(address - 0xA000);

        for (const auto& section : cart->getChipSections())
        {
            if (section.loadAddress != CART_HI_START)
                continue;

            if (section.bankNumber != currentBank)
                continue;

            if (section.data.size() != 0x2000)
                continue;

            return section.data[offset];
        }
    }

    return cart->sampleDataBus();
}

bool SuperZaxxonMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart || bank > 1)
        return false;

    const Cartridge::chipSection* low = nullptr;
    const Cartridge::chipSection* high = nullptr;

    // Locate the fixed ROML and requested ROMH bank.
    for (const auto& section : cart->getChipSections())
    {
        if (section.loadAddress == CART_LO_START && section.bankNumber == 0 && (section.data.size() == 0x1000 ||
            section.data.size() == 0x2000))
        {
            low = &section;
        }
        else if (section.loadAddress == CART_HI_START && section.bankNumber == bank && section.data.size() == 0x2000)
            high = &section;
    }

    // Validate both ROM sections before changing memory.
    if (!low || !high)
        return false;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);

    // Map ROML, mirroring only when the CHIP is 4K.
    for (size_t i = 0; i < 0x2000; ++i)
    {
        const size_t offset = low->data.size() == 0x1000 ? (i & 0x0FFF) : i;

        cart->writeCartridge(static_cast<uint16_t>(i), low->data[offset], cartLocation::LO);
    }

    // Map the requested ROMH bank.
    for (size_t i = 0; i < 0x2000; ++i)
        cart->writeCartridge(static_cast<uint16_t>(i), high->data[i], cartLocation::HI);

    currentBank = bank;

    cart->setGameLine(false);
    cart->setExROMLine(false);

    return true;
}

bool SuperZaxxonMapper::applyMappingAfterLoad()
{
    return loadIntoMemory(currentBank);
}

bool SuperZaxxonMapper::romReadHandledByMapper(uint16_t address) const
{
    return address >= 0x8000 && address <= 0xBFFF;
}

bool SuperZaxxonMapper::readDrivesBus(uint16_t address) const
{
    if (!cart)
        return false;

    for (const auto& section : cart->getChipSections())
    {
        if (address >= 0x8000 && address <= 0x9FFF)
        {
            if (section.loadAddress == CART_LO_START && section.bankNumber == 0 && (section.data.size() == 0x1000 ||
                section.data.size() == 0x2000))
            {
                return true;
            }
        }
        else if (address >= 0xA000 && address <= 0xBFFF)
        {
            if (section.loadAddress == CART_HI_START && section.bankNumber == currentBank && section.data.size() == 0x2000)
                return true;
        }
    }

    return false;
}
