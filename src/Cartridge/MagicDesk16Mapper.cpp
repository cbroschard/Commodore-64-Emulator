// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Cartridge.h"
#include "Cartridge/MagicDesk16Mapper.h"

namespace
{
    constexpr bool isIO1(uint16_t address)
    {
        return address >= 0xDE00 &&
               address <= 0xDEFF;
    }
}

MagicDesk16Mapper::MagicDesk16Mapper() :
    magicDeskBank(0),
    disabled(false)
{

}

MagicDesk16Mapper::~MagicDesk16Mapper() = default;

void MagicDesk16Mapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("MD16");
    wrtr.writeU32(1); // version
    wrtr.writeU8(magicDeskBank);
    wrtr.writeBool(disabled);
    wrtr.endChunk();
}

bool MagicDesk16Mapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "MD16", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(magicDeskBank)) { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(disabled))    { rdr.exitChunkPayload(chunk); return false; }

    magicDeskBank &= 0x7F; // safety

    rdr.exitChunkPayload(chunk);
    return true;
}

uint8_t MagicDesk16Mapper::read(uint16_t address)
{
    (void)address;
    return cart ? cart->sampleDataBus() : 0xFF;
}

void MagicDesk16Mapper::write(uint16_t address, uint8_t value)
{
    if (!cart || !isIO1(address))
        return;

    const uint8_t newBank = static_cast<uint8_t>(value & getBankMask());

    const bool newDisabled = (value & 0x80) != 0;

    // Bank selection occurs even when disabling ROM.
    if (newBank != magicDeskBank)
    {
        if (!loadIntoMemory(newBank))
            return;
    }

    disabled = newDisabled;

    // Both low  = 16K cartridge enabled.
    // Both high = cartridge disabled.
    cart->setGameLine(disabled);
    cart->setExROMLine(disabled);
}

uint8_t MagicDesk16Mapper::peek(uint16_t address) const
{
    if (!cart)
        return 0xFF;

    if (isIO1(address))
        return static_cast<uint8_t>((magicDeskBank & getBankMask()) | (disabled ? 0x80 : 0x00));

    return cart->sampleDataBus();
}

bool MagicDesk16Mapper::loadIntoMemory(uint8_t bank)
{
    if (!cart)
        return false;

    const uint8_t selectedBank = static_cast<uint8_t>(bank & getBankMask());
    const Cartridge::chipSection* selectedSection = nullptr;

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber != selectedBank)
            continue;

        if (section.loadAddress != CART_LO_START && section.loadAddress != CART_HI_START)
            continue;

        if (section.data.size() != 0x4000)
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
        {
            cart->writeCartridge(static_cast<uint16_t>(i), selectedSection->data[i], cartLocation::LO);
            cart->writeCartridge(static_cast<uint16_t>(i), selectedSection->data[i + 0x2000], cartLocation::HI);
        }
    }

    magicDeskBank = selectedBank;

    return true;
}

bool MagicDesk16Mapper::applyMappingAfterLoad()
{
    if (!cart)
        return false;

    // Restore the selected ROM bank even when disabled.
    if (!loadIntoMemory(magicDeskBank))
        return false;

    cart->setGameLine(disabled);
    cart->setExROMLine(disabled);

    return true;
}

void MagicDesk16Mapper::reset()
{
    magicDeskBank = 0;
    disabled = false;

    if (!cart)
        return;

    if (!loadIntoMemory(magicDeskBank))
        return;

    cart->setGameLine(false);
    cart->setExROMLine(false);
}

bool MagicDesk16Mapper::readDrivesBus(uint16_t address) const
{
    (void)address;
    return false;
}

uint8_t MagicDesk16Mapper::getBankMask() const
{
    if (!cart)
        return 0x7F;

    uint16_t highestBank = 0;

    for (const auto& section : cart->getChipSections())
    {
        if (section.loadAddress != CART_LO_START && section.loadAddress != CART_HI_START)
            continue;

        if (section.data.size() != 0x4000)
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

    if (highestBank >= 2)
        return 0x03;

    return 0x01;
}
