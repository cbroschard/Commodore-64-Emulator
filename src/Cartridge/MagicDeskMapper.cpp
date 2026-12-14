// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.

#include "Cartridge.h"
#include "Cartridge/MagicDeskMapper.h"

namespace
{
    constexpr bool isIO1(uint16_t address)
    {
        return address >= 0xDE00 && address <= 0xDEFF;
    }
}

MagicDeskMapper::MagicDeskMapper() :
    magicDeskBank(0),
    disabled(false)
{

}

MagicDeskMapper::~MagicDeskMapper() = default;

void MagicDeskMapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("MDK0");
    wrtr.writeU32(1); // version
    wrtr.writeU8(magicDeskBank);
    wrtr.writeBool(disabled);
    wrtr.endChunk();
}

bool MagicDeskMapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "MDK0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;

    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(magicDeskBank)) { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readBool(disabled))    { rdr.exitChunkPayload(chunk); return false; }

    magicDeskBank &= getBankMask();

    rdr.exitChunkPayload(chunk);
    return true;
}

void MagicDeskMapper::reset()
{
    if (!cart)
        return;

    magicDeskBank = 0;
    disabled = false;

    if (!loadIntoMemory(0))
        return;

    // Restore standard 8K cartridge mapping.
    cart->setGameLine(true);
    cart->setExROMLine(false);
}

uint8_t MagicDeskMapper::getBankMask() const
{
    if (!cart)
        return 0x7F;

    uint16_t highestBank = 0;

    // Determine the required physical address lines
    // using the highest CHIP bank number.
    for (const auto& section : cart->getChipSections())
    {
        if (section.loadAddress != 0x8000 &&
            section.loadAddress != 0xA000)
            continue;

        if (section.data.size() != 0x2000)
            continue;

        if (section.bankNumber > highestBank)
            highestBank = section.bankNumber;
    }

    if (highestBank >= 64)
        return 0x7F;

    if (highestBank >= 32)
        return 0x3F;

    if (highestBank >= 16)
        return 0x1F;

    if (highestBank >= 8)
        return 0x0F;

    if (highestBank >= 4)
        return 0x07;

    return 0x03;
}

uint8_t MagicDeskMapper::read(uint16_t address)
{
    // Magic Desk has a write-only banking register.
    // CPU reads must return open-bus data.
    (void)address;

    return cart ? cart->sampleDataBus() : 0xFF;
}

uint8_t MagicDeskMapper::peek(uint16_t address) const
{
    // Allow the ML Monitor to inspect the register
    // without exposing it to normal CPU reads.
    if (isIO1(address))
        return static_cast<uint8_t>((magicDeskBank & getBankMask()) | (disabled ? 0x80 : 0x00));

    return cart ? cart->sampleDataBus() : 0xFF;
}

void MagicDeskMapper::write(uint16_t address, uint8_t value)
{
    if (!cart || !isIO1(address))
        return;

    const uint8_t newBank = static_cast<uint8_t>(value & getBankMask());

    const bool newDisabled = (value & 0x80) != 0;

    // The bank register is updated even when the
    // same write disables cartridge ROM.
    if (newBank != magicDeskBank)
    {
        if (!loadIntoMemory(newBank))
            return;
    }

    disabled = newDisabled;

    // GAME remains inactive in both operating modes.
    cart->setGameLine(true);

    // EXROM low = 8K cartridge mode.
    // EXROM high = cartridge ROM disabled.
    cart->setExROMLine(disabled);
}

bool MagicDeskMapper::loadIntoMemory(uint8_t bank)
{
    if (!cart)
        return false;

    bank &= getBankMask();

    const Cartridge::chipSection* selectedSection = nullptr;

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber != bank)
            continue;

        if (section.loadAddress != 0x8000 && section.loadAddress != 0xA000)
            continue;

        if (section.data.size() != 0x2000)
            continue;

        selectedSection = &section;
        break;
    }

    cart->clearCartridge(cartLocation::LO);

    // Map the selected CHIP into the ROML window.
    // Unpopulated banks remain filled with $FF.
    if (selectedSection)
    {
        for (size_t i = 0; i < 0x2000; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), selectedSection->data[i], cartLocation::LO);
    }

    magicDeskBank = bank;

    return true;
}

bool MagicDeskMapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    magicDeskBank &= getBankMask();

    // Restore the selected bank regardless of whether
    // cartridge ROM is currently visible.
    if (!loadIntoMemory(magicDeskBank))
        return false;

    cart->setGameLine(true);
    cart->setExROMLine(disabled);

    return true;
}

bool MagicDeskMapper::readDrivesBus(uint16_t address) const
{
    // The write-only banking register does not
    // drive the data bus during CPU reads.
    (void)address;
    return false;
}
