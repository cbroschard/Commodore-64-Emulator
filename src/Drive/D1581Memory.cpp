// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Drive/D1581.h"
#include "Drive/D1581Memory.h"

D1581Memory::D1581Memory() :
    driveCPU(nullptr),
    parentPeripheral(nullptr),
    lastBus(0xFF)
{
    D1581RAM.resize(RAM_SIZE);
    D1581ROM.resize(ROM_SIZE);
}

D1581Memory::~D1581Memory() = default;

void D1581Memory::attachPeripheralInstance(Peripheral* parentPeripheral)
{
    this->parentPeripheral = parentPeripheral;

    cia.attachPeripheralInstance(parentPeripheral);
    fdc.attachPeripheralInstance(parentPeripheral);

    auto* host = dynamic_cast<FloppyControllerHost*>(parentPeripheral);
    fdc.attachFloppyeControllerHostInstance(host);
}

void D1581Memory::saveState(StateWriter& wrtr) const
{
    wrtr.writeU32(1);

    // Dump RAM
    wrtr.writeU32(static_cast<uint32_t>(D1581RAM.size()));
    wrtr.writeVectorU8(D1581RAM);

    // Dump last bus
    wrtr.writeU8(lastBus);
}

bool D1581Memory::loadState(StateReader& rdr)
{
    // Version
    uint32_t ver = 0;
    if (!rdr.readU32(ver)) return false;
    if (ver != 1) return false;

    // RAM size validation
    uint32_t ramSize = 0;
    if (!rdr.readU32(ramSize)) return false;

    // Ensure save file matches expected RAM size
    if (ramSize != D1581RAM.size())
        return false;

    // RAM contents
    if (!rdr.readVectorU8(D1581RAM)) return false;

    // Last bus value
    if (!rdr.readU8(lastBus)) return false;

    return true;
}

void D1581Memory::reset()
{
    // Clear RAM
    std::fill(D1581RAM.begin(), D1581RAM.end(), 0x00);

    // Default return for open bus
    lastBus = 0xFF;

    // Reset chips
    cia.reset();
    fdc.setInputClockHz(2000000);
    fdc.reset();
    fdc.setSectorSize(512);
}

void D1581Memory::tick(uint32_t cycles)
{
    while(cycles-- > 0)
    {
        cia.tick(1);
        fdc.tick(1);

        if (parentPeripheral)
        {
            auto* drive = static_cast<D1581*>(parentPeripheral);
            drive->updateIRQ();
        }
    }
}

bool D1581Memory::initialize(const std::string& fileName)
{
    // Clear RAM/ROM
    std::fill(D1581RAM.begin(), D1581RAM.end(), 0x00);
    std::fill(D1581ROM.begin(), D1581ROM.end(), 0x00);

    // Attempt to load passed in ROM file
    if (!loadROM(fileName)) return false;

    // Reset all chips before we return
    reset();

    // All good
    return true;
}

uint8_t D1581Memory::debugPeekRAM(uint16_t address) const
{
    if (address >= RAM_START && address <= RAM_END)
        return D1581RAM[address - RAM_START];

    return 0xFF;
}

uint8_t D1581Memory::read(uint16_t address)
{
    uint8_t value = lastBus;

    if (address >= RAM_START && address <= RAM_END)
    {
        value = D1581RAM[address - RAM_START];
    }
    else if (address >= CIA_START && address <= CIA_END)
    {
        const uint16_t reg = (address - CIA_START) & 0x000F;
        value = cia.readRegister(reg);

        if (reg == 1)
        {
            const uint16_t pc = driveCPU ? driveCPU->getPC() : 0xFFFF;
            uint16_t retTarget = 0xFFFF;

            if (driveCPU)
            {
                const uint8_t sp = driveCPU->getSP();
                const uint8_t retLo = debugPeekRAM(0x0100u + static_cast<uint8_t>(sp + 1));
                const uint8_t retHi = debugPeekRAM(0x0100u + static_cast<uint8_t>(sp + 2));
                const uint16_t pushedRet = static_cast<uint16_t>(retLo) |(static_cast<uint16_t>(retHi) << 8);

                retTarget = static_cast<uint16_t>(pushedRet + 1);
            }

            cia.recordDebugCIARead(pc, retTarget, address, static_cast<uint8_t>(reg), value);
        }
    }
    else if (address >= FDC_START && address <= FDC_END)
    {
        const uint16_t reg = (address - FDC_START) & 0x0003;
        value = fdc.readRegister(reg);
    }
    else if (address >= ROM_START && address <= ROM_END)
    {
        value = D1581ROM[address - ROM_START];
    }

    if (parentPeripheral)
    {
        auto* drive = static_cast<D1581*>(parentPeripheral);
        drive->checkWatchRead(address, value);
    }

    lastBus = value;
    return value;
}

void D1581Memory::write(uint16_t address, uint8_t value)
{
    lastBus = value;

    if (parentPeripheral)
    {
        auto* drive = static_cast<D1581*>(parentPeripheral);
        drive->checkWatchWrite(address, value);
    }

    if (address >= RAM_START && address <= RAM_END)
    {
        D1581RAM[address - RAM_START] = value;
    }
    else if (address >= CIA_START && address <= CIA_END)
    {
        const uint16_t reg = (address - CIA_START) & 0x000F;

        cia.writeRegister(reg, value);

        if (reg == 1 || reg == 3 || reg == 0x0C || reg == 0x0D || reg == 0x0E)
        {
            const uint16_t pcAfter = driveCPU ? driveCPU->getPC() : 0xFFFF;
            const uint16_t opPC = (pcAfter != 0xFFFF) ? static_cast<uint16_t>(pcAfter - 3) : 0xFFFF;
            uint16_t retTarget = 0xFFFF;

            if (driveCPU)
            {
                const uint8_t sp = driveCPU->getSP();
                const uint8_t retLo = debugPeekRAM(0x0100u + static_cast<uint8_t>(sp + 1));
                const uint8_t retHi = debugPeekRAM(0x0100u + static_cast<uint8_t>(sp + 2));
                const uint16_t pushedRet = static_cast<uint16_t>(retLo) |(static_cast<uint16_t>(retHi) << 8);

                retTarget = static_cast<uint16_t>(pushedRet + 1);
            }

            cia.recordDebugCIAWrite(opPC, retTarget, address, static_cast<uint8_t>(reg), value);
        }
    }
    else if (address >= FDC_START && address <= FDC_END)
    {
        const uint16_t reg = (address - FDC_START) & 0x0003;
        fdc.writeRegister(reg, value);
    }
}

uint8_t D1581Memory::peek(uint16_t address) const
{
    if (address >= RAM_START && address <= RAM_END)
        return D1581RAM[address - RAM_START];
    else if (address >= ROM_START && address <= ROM_END)
        return D1581ROM[address - ROM_START];

    return 0xFF;
}

bool D1581Memory::loadROM(const std::string& filename)
{
    std::ifstream f(filename, std::ios::binary | std::ios::ate);
    if (!f) return false;

    const auto size = static_cast<size_t>(f.tellg());
    f.seekg(0, std::ios::beg);

    if (size != 0x4000 && size != 0x8000) return false; // accept only 16K or 32K

    std::vector<uint8_t> buf(size);
    if (!f.read(reinterpret_cast<char*>(buf.data()), buf.size())) return false;

    std::fill(D1581ROM.begin(), D1581ROM.end(), 0xFF);

    if (size == 0x8000)
    {
        // 32K -> $8000-$FFFF
        std::copy(buf.begin(), buf.end(), D1581ROM.begin());
    }
    else
    {
        // 16K -> map to $C000-$FFFF (upper half of ROM window)
        const size_t off = 0x4000; // offset inside our 32K vector
        std::copy(buf.begin(), buf.end(), D1581ROM.begin() + off);
    }
    return true;
}
