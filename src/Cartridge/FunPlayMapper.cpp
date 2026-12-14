// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/FunPlayMapper.h"

FunPlayMapper::FunPlayMapper() :
    selectedBank(0)
{

}

FunPlayMapper::~FunPlayMapper() = default;

void FunPlayMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("FUN0");
    wrtr.writeU32(1); // version
    wrtr.writeU8(selectedBank);
    wrtr.endChunk();
}

bool FunPlayMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "FUN0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(selectedBank))  { rdr.exitChunkPayload(chunk); return false; }

    rdr.exitChunkPayload(chunk);
    return true;
}

void FunPlayMapper::reset()
{
    selectedBank = 0;

    if (!cart)
        return;

    cart->setGameLine(true);
    cart->setExROMLine(false);
}

uint8_t FunPlayMapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    if (address >= 0x8000 && address <= 0x9FFF)
    {
        const uint16_t encodedBank = ((selectedBank & 0x07) << 3) | ((selectedBank & 0x08) >> 3);
        const uint16_t offset = address - 0x8000;

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber == encodedBank && section.loadAddress == 0x8000 && offset < section.data.size())
                return section.data[offset];
        }
    }

    return cart->sampleDataBus();
}

void FunPlayMapper::write(uint16_t address, uint8_t value)
{
    if (!cart)
        return;

    // Entire IO1 range is decoded.
    if ((address & 0xFF00) != 0xDE00)
        return;

    // Decode logical bank.
    const uint8_t bank = static_cast<uint8_t>(
        ((value >> 3) & 0x07) |
        ((value & 0x01) << 3)
    );

    // Bank selection occurs regardless of ROM enable state.
    if (!loadIntoMemory(bank))
        return;

    const uint8_t control = value & 0xC6;

    switch (control)
    {
        case 0x00:
        {
            // Enable standard 8K cartridge mapping.
            cart->setGameLine(true);
            cart->setExROMLine(false);
            break;
        }

        case 0x86:
        {
            // Disable cartridge ROM.
            cart->setGameLine(true);
            cart->setExROMLine(true);
            break;
        }

        default:
        {
            // Unknown control combination.
            // Preserve existing GAME and EXROM levels.
            break;
        }
    }
}

bool FunPlayMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart)
        return false;

    bank &= 0x0F;

    const uint16_t encodedBank = ((bank & 0x07) << 3) |((bank & 0x08) >> 3);

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber == encodedBank && section.loadAddress == 0x8000 && section.data.size() == 0x2000)
        {
            selectedBank = bank;
            return true;
        }
    }

    return false;
}

bool FunPlayMapper::applyMappingAfterLoad()
{
    // clamp for safety
    selectedBank &= 0x0F;
    return loadIntoMemory(selectedBank);
}

bool FunPlayMapper::readDrivesBus(uint16_t address) const
{
    return cart && !cart->getExROMLine() && cart->getGameLine() && address >= 0x8000 && address <= 0x9FFF;
}

bool FunPlayMapper::romReadHandledByMapper(uint16_t address) const
{
    return cart && cart->getGameLine() && !cart->getExROMLine() && address >= 0x8000 && address <= 0x9FFF;
}
