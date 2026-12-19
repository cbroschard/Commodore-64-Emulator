// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author::
#include "Bus.h"
#include "Cartridge.h"
#include "Cartridge/SuperSnapshotV5Mapper.h"

SuperSnapshotV5Mapper::SuperSnapshotV5Mapper() :
    selectedBank(0xFF)
{
    ctrl.decode();
}

SuperSnapshotV5Mapper::~SuperSnapshotV5Mapper() = default;

void SuperSnapshotV5Mapper::SS5Control::save(StateWriter& wrtr) const
{
    wrtr.writeU8(raw);
}

bool SuperSnapshotV5Mapper::SS5Control::load(StateReader& rdr)
{
    if (!rdr.readU8(raw))           return false;
    return true;
}

void SuperSnapshotV5Mapper::SS5Control::decode()
{
    // ROM/RAM bank selection.
    bank = 0;
    bank |= static_cast<uint8_t>((raw >> 2) & 0x01);
    bank |= static_cast<uint8_t>(((raw >> 4) & 0x01) << 1);
    bank |= static_cast<uint8_t>(((raw >> 5) & 0x01) << 2);

    // Bit 3: active-low ROM enable.
    enabled = (raw & 0x08) == 0;

    // Bit 1: inverted EXROM.
    exromHigh = (raw & 0x02) == 0;

    // Bit 0: GAME line.
    gameLow = (raw & 0x01) == 0;
}

void SuperSnapshotV5Mapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("SSV5");
    wrtr.writeU32(1); // version

    ctrl.save(wrtr);

    wrtr.endChunk();
}

bool SuperSnapshotV5Mapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "SSV5", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))          { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                   { rdr.exitChunkPayload(chunk); return false; }

    if (!ctrl.load(rdr))            { rdr.exitChunkPayload(chunk); return false; }

    // Apply immediately
    ctrl.decode();
    selectedBank = 0xFF; // force reload of bank contents on state load

    rdr.exitChunkPayload(chunk);
    return true;
}

void SuperSnapshotV5Mapper::reset()
{
    selectedBank = 0xFF;

    ctrl.raw = 0x00;
    ctrl.decode();

    (void)applyMappingAfterLoad();
}

uint8_t SuperSnapshotV5Mapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    if (address >= 0xDE00 && address <= 0xDEFF)
    {
        if (!ctrl.enabled)
            return cart->sampleDataBus();

        const uint8_t bank = getActiveROMBank();
        const uint16_t offset = static_cast<uint16_t>(0x1E00u + (address & 0x00FF));

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber != bank)
                continue;

            if (section.loadAddress != 0x8000)
                continue;

            if (offset < section.data.size())
                return section.data[offset];
        }

        return cart->sampleDataBus();
    }

    return cart->sampleDataBus();
}

void SuperSnapshotV5Mapper::write(uint16_t address, uint8_t value)
{
    if (!cart || !ctrl.enabled)
        return;

    if (address < 0xDE00 || address > 0xDEFF)
        return;

    ctrl.raw = value & 0x3F;
    ctrl.decode();

    (void)applyMappingAfterLoad();
}

uint8_t SuperSnapshotV5Mapper::peek(uint16_t address) const
{
    if (!cart)
        return 0xFF;

    if (!ctrl.enabled)
        return cart->sampleDataBus();

    if (address >= 0xDE00 && address <= 0xDEFF)
    {
        const uint8_t bank = getActiveROMBank();
        const uint16_t offset = static_cast<uint16_t>(0x1E00u + (address & 0x00FF));

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber != bank)
                continue;

            if (section.loadAddress != 0x8000)
                continue;

            if (offset < section.data.size())
                return section.data[offset];
        }

        return cart->sampleDataBus();
    }

    return cart->sampleDataBus();
}

bool SuperSnapshotV5Mapper::loadIntoMemory(uint8_t bank)
{
    if (!cart)
        return false;

    if (bank > getROMBankMask())
        return false;

    const auto& sections = cart->getChipSections();

    // Validate the requested bank before clearing ROM.
    bool bankExists = false;

    for (const auto& s : sections)
    {
        if (s.bankNumber == bank && !s.data.empty())
        {
            bankExists = true;
            break;
        }
    }

    if (!bankExists)
        return false;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);
    cart->clearCartridge(cartLocation::HI_E000);

    bool any = false;
    for (const auto& s : sections)
    {
        if (s.bankNumber != bank) continue;
        any = true;

        // 16K chip (rare for SSv5, but handle gracefully)
        if (s.data.size() == 0x4000)
        {
            // $8000-$9FFF -> LO
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);

            // $A000-$BFFF -> HI
            for (size_t i = 0x2000; i < 0x4000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i - 0x2000), s.data[i], cartLocation::HI);

            // Map the upper 8K ROMH into the Ultimax window.
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[0x2000 + i], cartLocation::HI_E000);

            continue;
        }

        // 8K chip sections are the normal case
        if (s.data.size() == 0x2000)
        {
            const uint16_t la = s.loadAddress;

            if (la == 0x8000)
            {
                // ROML
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);

                // Mirror into $E000 to keep Ultimax vectors stable
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
                continue;
            }
            else if (la == 0xA000)
            {
                // ROMH (if present in CRT)
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI);
                continue;
            }
            else if (la == 0xE000)
            {
                // Explicit $E000
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
                continue;
            }

            // Fallback -> treat as ROML + mirror
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
            continue;
        }

        // Fallback clamp
        const size_t size = std::min(s.data.size(), static_cast<size_t>(0x2000));
        for (size_t i = 0; i < size; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);
        for (size_t i = 0; i < size; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
    }

    // Update the bank only after successful loading.
    if (any)
        selectedBank = bank;

    return any;
}

bool SuperSnapshotV5Mapper::applyMappingAfterLoad()
{
    if (!bus || !cart)
        return false;

    if (!ctrl.enabled)
    {
        bus->setROMLOverlayIsRAM(false);
        cart->setGameLine(true);
        cart->setExROMLine(true);
        return true;
    }

    const uint8_t newBank = ctrl.bank & getROMBankMask();

    if (selectedBank != newBank)
    {
        if (!loadIntoMemory(newBank))
            return false;
    }

    cart->setGameLine(!ctrl.gameLow);
    cart->setExROMLine(ctrl.exromHigh);

    bus->setROMLOverlayIsRAM(false);

    return true;
}

const char* SuperSnapshotV5Mapper::getButtonName(uint32_t buttonIndex) const
{
    switch (buttonIndex)
    {
        case 0: return "Freeze";
        case 1: return "Reset";
        default: return "";
    }
}

void SuperSnapshotV5Mapper::pressButton(uint32_t buttonIndex)
{
    switch (buttonIndex)
    {
        case 0:
            pressFreeze();
            break;

        case 1:
            pressReset();
            break;

        default:
            break;
    }
}

void SuperSnapshotV5Mapper::pressFreeze()
{
    if (!cart)
        return;

    ctrl.raw = 0x00;   // enabled, GAME low, EXROM high, bank 0
    ctrl.decode();

    (void)loadIntoMemory(0);

    cart->setExROMLine(true); // Ultimax
    cart->setGameLine(false);

    cart->requestCartridgeNMI();
}

void SuperSnapshotV5Mapper::pressReset()
{
    reset();

    if (cart)
        cart->requestWarmReset();
}

bool SuperSnapshotV5Mapper::readDrivesBus(uint16_t address) const
{
    if (!cart || !ctrl.enabled)
        return false;

    if (address < 0xDE00 || address > 0xDEFF)
        return false;

    const uint8_t bank = getActiveROMBank();
    const uint16_t offset = static_cast<uint16_t>(0x1E00u + (address & 0x00FF));

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber != bank)
            continue;

        if (section.loadAddress != 0x8000)
            continue;

        if (offset < section.data.size())
            return true;
    }

    return false;
}

uint8_t SuperSnapshotV5Mapper::getROMBankMask() const
{
    if (!cart)
        return 0x03;

    for (const auto& section : cart->getChipSections())
    {
        if (section.bankNumber >= 4 && section.bankNumber <= 7 && section.loadAddress == 0x8000 && section.data.size() >= 0x2000)
            return 0x07;
    }

    return 0x03;
}

uint8_t SuperSnapshotV5Mapper::getActiveROMBank() const
{
    if (selectedBank != 0xFF)
        return selectedBank;

    return static_cast<uint8_t>(ctrl.bank & getROMBankMask());
}
