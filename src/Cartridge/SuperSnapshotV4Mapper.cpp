// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Bus.h"
#include "Cartridge.h"
#include "Cartridge/SuperSnapshotV4Mapper.h"

SuperSnapshotV4Mapper::SuperSnapshotV4Mapper() :
    freezeActive(false),
    selectedBank(0xFF)
{

}

SuperSnapshotV4Mapper::~SuperSnapshotV4Mapper() = default;

void SuperSnapshotV4Mapper::SS4Control::save(StateWriter& wrtr) const
{
    wrtr.writeU8(df00);
    wrtr.writeU8(df01);
    wrtr.writeU8(df00Last);
    wrtr.writeU8(df01Last);

    // Preserve effective mapping state.
    wrtr.writeBool(ultimax);
    wrtr.writeBool(map16k);
    wrtr.writeBool(map8k);
    wrtr.writeBool(ramAtROML);
}

bool SuperSnapshotV4Mapper::SS4Control::load(StateReader& rdr, uint32_t version)
{
    if (!rdr.readU8(df00))     return false;
    if (!rdr.readU8(df01))     return false;
    if (!rdr.readU8(df00Last)) return false;
    if (!rdr.readU8(df01Last)) return false;

    if (version >= 2)
    {
        if (!rdr.readBool(ultimax))   return false;
        if (!rdr.readBool(map16k))    return false;
        if (!rdr.readBool(map8k))     return false;
        if (!rdr.readBool(ramAtROML)) return false;

        // Reconstruct fields derived directly from DF00.
        bank = (df00 >> 2) & 0x01;
        cartDisabled = (df00 & 0x08) != 0;

        // Never generate a synthetic freeze-release strobe.
        releaseFreeze = false;
    }
    else
    {
        // Best-effort compatibility with older save states.
        rebuildFromSavedState();
    }

    return true;
}

void SuperSnapshotV4Mapper::SS4Control::decodeFromDF00()
{
    const uint8_t old = df00Last;
    df00Last = df00;

    // bit2 bank
    bank = (df00 >> 2) & 0x01;

    // bit3 disable
    cartDisabled = (df00 & 0x08) != 0;

    // bit1 is a STROBE: treat as rising edge (0 -> 1)
    const bool oldB1 = (old  & 0x02) != 0;
    const bool newB1 = (df00 & 0x02) != 0;
    releaseFreeze = (!oldB1 && newB1);

    // Special rule: if bit0, bit1, bit7 are all 0 => ultimax + RAM at ROML
    const bool b0 = (df00 & 0x01) != 0;
    const bool b1 = (df00 & 0x02) != 0;
    const bool b7 = (df00 & 0x80) != 0;

    if (!b0 && !b1 && !b7)
    {
        ultimax   = true;
        ramAtROML = true;
        map16k = map8k = false;
        return;
    }

    // Otherwise: bit0 selects 16K vs 8K mapping
    ultimax   = false;
    ramAtROML = false;

    if (!b0)
    {
        map16k = true;
        map8k  = false;
    }
    else
    {
        map16k = false;
        map8k  = true;
    }
}

void SuperSnapshotV4Mapper::SS4Control::applyDF01Write(uint8_t newVal)
{
    const uint8_t old = df01Last;
    df01 = newVal;

    if (static_cast<uint8_t>(old - 1) == newVal)
    {
        // ultimax + RAM at ROML
        ultimax   = true;
        ramAtROML = true;
        map16k = map8k = false;
    }
    else if (static_cast<uint8_t>(old + 1) == newVal)
    {
        // back to ROM at ROML; restore 8K/16K decision from DF00 bit0
        ultimax   = false;
        ramAtROML = false;

        const bool b0 = (df00 & 0x01) != 0;
        map16k = !b0;
        map8k  =  b0;
    }

    df01Last = newVal;
}

void SuperSnapshotV4Mapper::SS4Control::rebuildFromSavedState()
{
    decodeFromDF00();

    // suppress any synthetic load-time strobe
    releaseFreeze = false;

    // Reconstruct DF01-derived mode state from saved df01/df01Last relation.
    const uint8_t old = df01Last;

    if (static_cast<uint8_t>(old - 1) == df01)
    {
        ultimax   = true;
        ramAtROML = true;
        map16k = map8k = false;
    }
    else if (static_cast<uint8_t>(old + 1) == df01)
    {
        ultimax   = false;
        ramAtROML = false;

        const bool b0 = (df00 & 0x01) != 0;
        map16k = !b0;
        map8k  =  b0;
    }
}

void SuperSnapshotV4Mapper::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("SSS4");
    wrtr.writeU32(2); // version

    ctrl.save(wrtr);
    preFreezeCtrl.save(wrtr);

    wrtr.writeBool(freezeActive);

    wrtr.endChunk();
}

bool SuperSnapshotV4Mapper::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "SSS4", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;

    if (!rdr.readU32(ver))              { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1 && ver != 2)           { rdr.exitChunkPayload(chunk); return false; }

    if (!ctrl.load(rdr, ver))           { rdr.exitChunkPayload(chunk); return false; }

    if (!preFreezeCtrl.load(rdr, ver))  { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readBool(freezeActive))    { rdr.exitChunkPayload(chunk); return false; }

    // Force ROM bank reload.
    selectedBank = 0xFF;

    rdr.exitChunkPayload(chunk);
    return true;
}

void SuperSnapshotV4Mapper::reset()
{
    freezeActive = false;
    selectedBank = 0xFF;

    // Restore initial control state.
    ctrl = SS4Control{};
    preFreezeCtrl = ctrl;

    // Restore ROM mapping and RAM overlay.
    (void)applyMappingAfterLoad();
}

uint8_t SuperSnapshotV4Mapper::read(uint16_t address)
{
    if (!cart)
        return 0xFF;

    // IO1: mirror of the last 256 bytes of cartridge RAM.
    if ((address & 0xFF00) == 0xDE00)
    {
        if (!cart->hasCartridgeRAM())
            return cart->sampleDataBus();

        const size_t offset = 0x1F00 + (address & 0x00FF);
        return cart->readRAM(offset);
    }

    // IO2 $DF01: readable control register.
    if (address == 0xDF01)
        return ctrl.df01;

    // IO2 $DF02-$DFFF: ROM mirror.
    if (address >= 0xDF02 && address <= 0xDFFF)
    {
        const uint16_t index = static_cast<uint16_t>(0x1F00 + (address & 0x00FF));
        const uint8_t bank = selectedBank == 0xFF ? static_cast<uint8_t>(ctrl.bank & 0x01) : static_cast<uint8_t>(selectedBank & 0x01);

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber != bank)
                continue;

            if (section.loadAddress != 0x8000)
                continue;

            if (section.data.size() == 0x4000 || section.data.size() == 0x2000)
                return section.data[index];
        }

        return cart->sampleDataBus();
    }

    return cart->sampleDataBus();
}

void SuperSnapshotV4Mapper::write(uint16_t address, uint8_t value)
{
    // IO1: $DE00-$DEFF -> last page of cart RAM ($1F00-$1FFF in an 8K RAM)
    if ((address & 0xFF00) == 0xDE00)
    {
        if (cart && cart->hasCartridgeRAM())
        {
            const size_t offset = 0x1F00 + (address & 0x00FF);
            cart->writeRAM(offset, value);
        }
        return;
    }

    // IO2: $DF00-$DFFF -> control regs + mirrors
    if ((address & 0xFF00) == 0xDF00)
    {
        const uint8_t reg = static_cast<uint8_t>(address & 0x00FF);

        if (reg == 0x00)
        {
            ctrl.df00 = value;
            ctrl.decodeFromDF00();
            (void)applyMappingAfterLoad();
            return;
        }

        if (reg == 0x01)
        {
            ctrl.applyDF01Write(value);
            (void)applyMappingAfterLoad();
            return;
        }

        return;
    }
}

uint8_t SuperSnapshotV4Mapper::peek(uint16_t address) const
{
    if (!cart)
        return 0xFF;

    // IO1: mirror of the last 256 bytes of cartridge RAM.
    if ((address & 0xFF00) == 0xDE00)
    {
        if (!cart->hasCartridgeRAM())
            return cart->sampleDataBus();

        const size_t offset = 0x1F00u + static_cast<size_t>(address & 0x00FF);

        return cart->peekRAM(offset);
    }

    // $DF00 is write-only.
    if (address == 0xDF00)
        return cart->sampleDataBus();

    // $DF01 is a readable control register.
    if (address == 0xDF01)
        return ctrl.df01;

    // $DF02-$DFFF: ROM mirror.
    if (address >= 0xDF02 && address <= 0xDFFF)
    {
        const uint16_t index = static_cast<uint16_t>(0x1F00u + (address & 0x00FF));
        const uint8_t bank = selectedBank == 0xFF ? static_cast<uint8_t>(ctrl.bank & 0x01) : static_cast<uint8_t>(selectedBank & 0x01);

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber != bank)
                continue;

            if (section.loadAddress != 0x8000)
                continue;

            if (section.data.size() == 0x2000 || section.data.size() == 0x4000)
            {
                if (index < section.data.size())
                    return section.data[index];
            }
        }

        return cart->sampleDataBus();
    }

    return cart->sampleDataBus();
}

bool SuperSnapshotV4Mapper::loadIntoMemory(uint8_t bank)
{
    if (!cart) return false;

    bank &= 0x01; // SSv4 has 2 banks
    selectedBank = bank;

    cart->clearCartridge(cartLocation::LO);
    cart->clearCartridge(cartLocation::HI);
    cart->clearCartridge(cartLocation::HI_E000);

    const auto& sections = cart->getChipSections();

    bool any = false;
    for (const auto& s : sections)
    {
        if (s.bankNumber != bank) continue;
        any = true;

        // Most common: single 16K CHIP at $8000
        if (s.data.size() == 0x4000)
        {
            // $8000-$9FFF -> LO
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);

            // $A000-$BFFF -> HI
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[0x2000 + i], cartLocation::HI);

            // Ultimax safety mirror
            for (size_t i = 0; i < 0x2000; ++i)
                cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);

            break;
        }

        // Split 8K parts (handle gracefully)
        if (s.data.size() == 0x2000)
        {
            if (s.loadAddress == 0x8000)
            {
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);

                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
            }
            else if (s.loadAddress == 0xA000)
            {
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI);
            }
            else if (s.loadAddress == 0xE000)
            {
                for (size_t i = 0; i < 0x2000; ++i)
                    cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
            }
            continue;
        }

        // Fallback clamp
        const size_t size = std::min(s.data.size(), static_cast<size_t>(0x2000));
        for (size_t i = 0; i < size; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::LO);
        for (size_t i = 0; i < size; ++i)
            cart->writeCartridge(static_cast<uint16_t>(i), s.data[i], cartLocation::HI_E000);
        break;
    }

    return any;
}

bool SuperSnapshotV4Mapper::applyMappingAfterLoad()
{
    if (!bus || !cart)
        return false;

    // Process release-freeze strobe.
    if (ctrl.releaseFreeze)
    {
        ctrl.releaseFreeze = false;

        if (freezeActive)
        {
            freezeActive = false;
            ctrl = preFreezeCtrl;
            ctrl.releaseFreeze = false;
        }
    }

    // Disable cartridge mapping.
    if (ctrl.cartDisabled)
    {
        cart->setExROMLine(true);
        cart->setGameLine(true);
        bus->setROMLOverlayIsRAM(false);

        return true;
    }

    // Preserve bank zero while frozen.
    const uint8_t wantBank = freezeActive ? 0 : (ctrl.bank & 0x01);

    // Reload ROM only when the bank changes.
    if (selectedBank != wantBank)
    {
        if (!loadIntoMemory(wantBank))
            return false;
    }

    // Configure RAM overlay.
    bus->setROMLOverlayIsRAM(
        freezeActive || ctrl.ramAtROML);

    // Configure cartridge mapping.
    if (freezeActive || ctrl.ultimax)
    {
        // Ultimax mode.
        cart->setExROMLine(true);
        cart->setGameLine(false);
    }
    else if (ctrl.map16k)
    {
        // 16K cartridge mode.
        cart->setExROMLine(false);
        cart->setGameLine(false);
    }
    else
    {
        // 8K cartridge mode.
        cart->setExROMLine(false);
        cart->setGameLine(true);
    }

    return true;
}

const char* SuperSnapshotV4Mapper::getButtonName(uint32_t buttonIndex) const
{
    switch (buttonIndex)
    {
        case 0: return "Freeze";
        case 1: return "Reset";
        default: return "";
    }
}

void SuperSnapshotV4Mapper::pressButton(uint32_t buttonIndex)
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

void SuperSnapshotV4Mapper::pressFreeze()
{
    if (!cart || !bus) return;

    if (!freezeActive)
    {
        freezeActive = true;
        preFreezeCtrl = ctrl;
    }

    // Force bank 0 in freeze mode
    (void)loadIntoMemory(0);

    // Force Ultimax mapping while frozen
    cart->setExROMLine(true);
    cart->setGameLine(false);
    bus->setROMLOverlayIsRAM(true);

    cart->requestCartridgeNMI();
}

void SuperSnapshotV4Mapper::pressReset()
{
    reset();

    if (cart)
        cart->requestWarmReset();
}

bool SuperSnapshotV4Mapper::readDrivesBus(uint16_t address) const
{
    if (!cart)
        return false;

    // IO1 RAM mirror.
    if ((address & 0xFF00) == 0xDE00)
        return cart->hasCartridgeRAM();

    // $DF00 is write-only.
    if (address == 0xDF00)
        return false;

    // $DF01 is a readable register.
    if (address == 0xDF01)
        return true;

    // $DF02-$DFFF is a ROM mirror.
    if (address >= 0xDF02 && address <= 0xDFFF)
    {
        const uint8_t bank = selectedBank == 0xFF ? static_cast<uint8_t>(ctrl.bank & 0x01) : static_cast<uint8_t>(selectedBank & 0x01);

        for (const auto& section : cart->getChipSections())
        {
            if (section.bankNumber != bank)
                continue;

            if (section.loadAddress != 0x8000)
                continue;

            if (section.data.size() == 0x2000 || section.data.size() == 0x4000)
                return true;
        }
    }

    return false;
}
