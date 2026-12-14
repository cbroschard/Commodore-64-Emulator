// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.

#include "Cartridge.h"
#include "Cartridge/SuperGamesMapper.h"

SuperGamesMapper::SuperGamesMapper() :
    selectedBank(0),
    disabled(false),
    writeProtected(false)
{
}

SuperGamesMapper::~SuperGamesMapper() = default;

void SuperGamesMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("SGM0");
    wrtr.writeU32(1); // version

    wrtr.writeU8(selectedBank);
    wrtr.writeBool(disabled);
    wrtr.writeBool(writeProtected);

    wrtr.endChunk();
}

bool SuperGamesMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "SGM0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;

    if (!rdr.readU32(ver))              { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                       { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(selectedBank))      { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(disabled))        { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(writeProtected))  { rdr.exitChunkPayload(chunk); return false; }

    selectedBank &= 0x03;

    rdr.exitChunkPayload(chunk);
    return true;
}

void SuperGamesMapper::reset()
{
    if (!cart)
        return;

    // Reset releases the register write lock.
    writeProtected = false;

    // Restore bank zero and enable cartridge ROM.
    write(0xDF00, 0x00);
}

uint8_t SuperGamesMapper::read(uint16_t address)
{
    // The Super Games register is write-only.
    (void)address;

    return cart ? cart->sampleDataBus() : 0xFF;
}

void SuperGamesMapper::write(uint16_t address, uint8_t value)
{
    if (!cart)
        return;

    // Register is mirrored across the entire IO2 page.
    if (address < 0xDF00 || address > 0xDFFF)
        return;

    // Once locked, register writes are ignored until reset.
    if (writeProtected)
        return;

    const uint8_t newBank = static_cast<uint8_t>(value & 0x03);

    const bool newDisabled = (value & 0x04) != 0;
    const bool newWriteProtected = (value & 0x08) != 0;

    // Validate and map the new bank before updating
    // cartridge control state.
    if (!loadIntoMemory(newBank))
        return;

    disabled = newDisabled;

    // GAME and EXROM are controlled together.
    // Both low  = 16K cartridge mode.
    // Both high = cartridge disabled.
    cart->setGameLine(disabled);
    cart->setExROMLine(disabled);

    // Bit 3 permanently locks the register until reset.
    writeProtected = newWriteProtected;
}

bool SuperGamesMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart || bank > 0x03)
        return false;

    const Cartridge::chipSection* combined = nullptr;
    const Cartridge::chipSection* low = nullptr;
    const Cartridge::chipSection* high = nullptr;

    // Locate and validate the requested ROM bank.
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

    // A complete bank must contain both 8K ROM windows.
    if (!combined && (!low || !high))
        return false;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);

    if (combined)
    {
        // Standard Super Games CRT layout:
        // four 16K CHIP sections at $8000.
        for (size_t i = 0; i < 0x2000; ++i)
        {
            cart->writeCartridge(static_cast<uint16_t>(i), combined->data[i], cartLocation::LO);
            cart->writeCartridge(static_cast<uint16_t>(i), combined->data[i + 0x2000], cartLocation::HI);
        }
    }
    else
    {
        // Also support separate ROML and ROMH sections.
        for (size_t i = 0; i < 0x2000; ++i)
        {
            cart->writeCartridge(static_cast<uint16_t>(i), low->data[i], cartLocation::LO);
            cart->writeCartridge(static_cast<uint16_t>(i), high->data[i], cartLocation::HI);
        }
    }

    selectedBank = bank;

    return true;
}

bool SuperGamesMapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    // Restore both ROM windows, even when disabled.
    if (!loadIntoMemory(selectedBank))
        return false;

    cart->setGameLine(disabled);
    cart->setExROMLine(disabled);

    return true;
}

bool SuperGamesMapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}
