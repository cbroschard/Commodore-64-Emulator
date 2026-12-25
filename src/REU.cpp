// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Bus.h"
#include "CPU.h"
#include "DataBusLatch.h"
#include "IRQLine.h"
#include "REU.h"

REU::REU() :
    bus(nullptr),
    cpu(nullptr),
    dataBus(nullptr),
    irq(nullptr),
    model(REUModel::None),
    dmaInProgress(false),
    floatingBusValue(0xFF)
{

}

REU::~REU() = default;

void REU::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("REU0");
    wrtr.writeU32(2); //version

    // Dump registers
    wrtr.writeU8(regs.status);
    wrtr.writeU8(regs.command);

    wrtr.writeU16(regs.c64Address);

    wrtr.writeU16(regs.reuAddressLo);
    wrtr.writeU8(regs.reuBank);

    wrtr.writeU16(regs.transferLen);

    wrtr.writeU8(regs.irqMask);
    wrtr.writeU8(regs.addressControl);

    // Dump RAM
    wrtr.writeVectorU8(ram);

    wrtr.writeU16(shadowRegs.c64Address);
    wrtr.writeU16(shadowRegs.reuAddressLo);
    wrtr.writeU8(shadowRegs.reuBank);
    wrtr.writeU16(shadowRegs.transferLen);

    wrtr.writeU8(floatingBusValue);

    wrtr.writeU8(static_cast<uint8_t>(dmaState.phase));
    wrtr.writeU8(dmaState.transferType);
    wrtr.writeU32(dmaState.remaining);

    wrtr.writeBool(dmaState.verifyFailed);
    wrtr.writeBool(dmaState.endOfBlock);

    wrtr.writeU8(dmaState.c64Value);
    wrtr.writeU8(dmaState.reuValue);

    wrtr.endChunk();
}

bool REU::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "REU0", 4) == 0)
    {
        rdr.enterChunkPayload(chunk);

        uint32_t ver = 0;
        if (!rdr.readU32(ver))                  { rdr.exitChunkPayload(chunk); return false; }
        if (ver != 1 && ver != 2)               { rdr.exitChunkPayload(chunk); return false; }

        // Load registers
        if (!rdr.readU8(regs.status))           { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(regs.command))          { rdr.exitChunkPayload(chunk); return false; }

        if (!rdr.readU16(regs.c64Address))      { rdr.exitChunkPayload(chunk); return false; }

        if (!rdr.readU16(regs.reuAddressLo))    { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(regs.reuBank))          { rdr.exitChunkPayload(chunk); return false; }

        if (!rdr.readU16(regs.transferLen))     { rdr.exitChunkPayload(chunk); return false; }

        if (!rdr.readU8(regs.irqMask))          { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(regs.addressControl))   { rdr.exitChunkPayload(chunk); return false; }

        // Load RAM
        if (!rdr.readVectorU8(ram))             { rdr.exitChunkPayload(chunk); return false; }

        if (ver == 2)
        {
            if (!rdr.readU16(shadowRegs.c64Address))    { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU16(shadowRegs.reuAddressLo))  { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU8(shadowRegs.reuBank))        { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU16(shadowRegs.transferLen))   { rdr.exitChunkPayload(chunk); return false; }

            if (!rdr.readU8(floatingBusValue))          { rdr.exitChunkPayload(chunk); return false; }

            uint8_t phase = 0;

            if (!rdr.readU8(phase))                     { rdr.exitChunkPayload(chunk); return false; }

            if (phase > static_cast<uint8_t>(DMAPhase::VerifyExtraCycle))   { rdr.exitChunkPayload(chunk); return false; }

            dmaState.phase = static_cast<DMAPhase>(phase);

            if (!rdr.readU8(dmaState.transferType))     { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU32(dmaState.remaining))       { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readBool(dmaState.verifyFailed))   { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readBool(dmaState.endOfBlock))     { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU8(dmaState.c64Value))         { rdr.exitChunkPayload(chunk); return false; }
            if (!rdr.readU8(dmaState.reuValue))         { rdr.exitChunkPayload(chunk); return false; }

            // Validate the restored DMA state.
            if (dmaState.transferType > 3 || dmaState.remaining > 0x10000u || (dmaState.phase != DMAPhase::Idle &&
                 dmaState.remaining == 0) || (dmaState.phase == DMAPhase::SwapWrite && dmaState.transferType != 0x02) ||
                (dmaState.phase == DMAPhase::VerifyExtraCycle && dmaState.transferType != 0x03))
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }
        }
        else
        {
            // Compatibility with older save states.
            shadowRegs.c64Address = regs.c64Address;
            shadowRegs.reuAddressLo = regs.reuAddressLo;
            shadowRegs.reuBank = regs.reuBank;
            shadowRegs.transferLen = regs.transferLen;

            floatingBusValue = 0xFF;

            dmaState = DMATransferState{};
        }

        // Post load validation
        const std::size_t expectedBytes = bytesForREUModel(model);

        if (expectedBytes == 0)
        {
            ram.clear();
            model = REUModel::None;
        }
        else if (ram.size() != expectedBytes)
        {
            ram.resize(expectedBytes, 0x00);
        }

        regs.status = static_cast<uint8_t>((regs.status & ~SR_SIZE_FLAG) | baseStatusForModel());

        if (!isEnabled())
            dmaState = DMATransferState{};

        dmaInProgress = dmaState.phase != DMAPhase::Idle;

        updateIRQStatus();

        rdr.exitChunkPayload(chunk);
        return true;
    }

    // Not our chunk
    return false;
}

void REU::reset()
{
    dmaInProgress = false;
    floatingBusValue = 0xFF;
    dmaState = DMATransferState{};

    regs = REURegisters{};
    shadowRegs = REUShadowRegisters{};

    regs.status = baseStatusForModel();
    regs.command = CR_IMMEDIATE;

    regs.transferLen = 0xFFFF;

    regs.irqMask = IRQ_UNUSED_MASK;
    regs.addressControl = ACR_UNUSED_MASK;

    updateIRQStatus();
}

void REU::tickDMA()
{
    if (!isEnabled() || !bus || !dmaInProgress)
        return;

    const uint64_t cycle = cpu ? cpu->getTotalCycles() : 0;

    switch (dmaState.phase)
    {
        case DMAPhase::Idle:
            return;

        case DMAPhase::Requested:
        {
            // Capture the final register values after
            // pending CPU writes have completed.
            initializeDMAState();

            [[fallthrough]];
        }

        case DMAPhase::Transfer:
        {
            const uint16_t c64Addr = regs.c64Address;
            const uint32_t reuAddr = maskedREUAddress();

            switch (dmaState.transferType)
            {
                case 0x00: // C64 -> REU
                {
                    const uint8_t value = bus->readForDMA(c64Addr);

                    writeREUMemory(reuAddr, value);

                    floatingBusValue = value;

                    completeDMAByte();
                    break;
                }

                case 0x01: // REU -> C64
                {
                    const uint8_t value = readREUMemory(reuAddr);

                    floatingBusValue = value;

                    if (dataBus)
                        dataBus->drive(value, DataBusLatch::Driver::REU, cycle);

                    bus->writeForDMA(c64Addr, value);

                    completeDMAByte();
                    break;
                }

                case 0x02: // Swap - first cycle
                {
                    dmaState.c64Value = bus->readForDMA(c64Addr);
                    dmaState.reuValue = readREUMemory(reuAddr);
                    dmaState.phase = DMAPhase::SwapWrite;

                    break;
                }

                case 0x03: // Verify
                {
                    const uint8_t c64Value = bus->readForDMA(c64Addr);
                    const uint8_t reuValue = readREUMemory(reuAddr);

                    if (c64Value != reuValue)
                        dmaState.verifyFailed = true;

                    completeDMAByte();
                    break;
                }
            }

            break;
        }

        case DMAPhase::SwapWrite:
        {
            const uint16_t c64Addr = regs.c64Address;
            const uint32_t reuAddr = maskedREUAddress();

            if (dataBus)
                dataBus->drive(dmaState.reuValue, DataBusLatch::Driver::REU, cycle);

            bus->writeForDMA(c64Addr, dmaState.reuValue);

            writeREUMemory(reuAddr, dmaState.c64Value);

            completeDMAByte();
            break;
        }

        case DMAPhase::VerifyExtraCycle:
        {
            // Special REC behavior when verification
            // fails on the next-to-last byte.
            if (dmaState.remaining == 1)
            {
                const uint8_t c64Value = bus->readForDMA(regs.c64Address);
                const uint8_t reuValue = readREUMemory(maskedREUAddress());
                dmaState.endOfBlock = (c64Value == reuValue);
            }

            finishTransfer();
            break;
        }
    }
}

uint8_t REU::readIO(uint16_t address)
{
    const uint64_t cycle = cpu ? cpu->getTotalCycles() : 0;

    // The REU does not respond to its own I/O
    // registers while performing DMA.
    if (ownsDMABus())
        return dataBus ? dataBus->sample(cycle) : 0xFF;

    auto driveREU = [&](uint8_t value) -> uint8_t
    {
        if (dataBus)
            dataBus->drive(value, DataBusLatch::Driver::REU, cycle);

        return value;
    };

    const uint8_t reg = static_cast<uint8_t>(address & 0x1F);

    switch (reg)
    {
        case 0x00: // Status Register $DF00
        {
            const uint8_t value = regs.status;

            // Reading acknowledges the interrupt and clears
            // the end-of-block and verify-error flags.
            regs.status &= static_cast<uint8_t>(~SR_DYNAMIC_MASK);

            updateIRQStatus();

            return driveREU(value);
        }

        case 0x01: // Command Register $DF01
            return driveREU(regs.command);

        case 0x02: // C64 Address Low $DF02
            return driveREU(static_cast<uint8_t>(regs.c64Address & 0x00FF));

        case 0x03: // C64 Address High $DF03
            return driveREU(static_cast<uint8_t>((regs.c64Address >> 8) & 0x00FF));

        case 0x04: // REU Address Low $DF04
            return driveREU(static_cast<uint8_t>(regs.reuAddressLo & 0x00FF));

        case 0x05: // REU Address High $DF05
            return driveREU(static_cast<uint8_t>((regs.reuAddressLo >> 8) & 0x00FF));

        case 0x06: // REU Bank $DF06
            return driveREU(static_cast<uint8_t>(regs.reuBank | 0xF8));

        case 0x07: // Transfer Length Low $DF07
            return driveREU(static_cast<uint8_t>(regs.transferLen & 0x00FF));

        case 0x08: // Transfer Length High $DF08
            return driveREU(static_cast<uint8_t>((regs.transferLen >> 8) & 0x00FF));

        case 0x09: // IRQ Mask $DF09
            return driveREU(regs.irqMask | IRQ_UNUSED_MASK);

        case 0x0A: // Address Control $DF0A
            return driveREU(regs.addressControl | ACR_UNUSED_MASK);

        default:
            return driveREU(0xFF);
    }
}

uint8_t REU::peekIO(uint16_t address) const
{
    const uint8_t reg = static_cast<uint8_t>(address & 0x1F);

    switch (reg)
    {
        case 0x00:
            return regs.status;

        case 0x01:
            return regs.command;

        case 0x02:
            return static_cast<uint8_t>(regs.c64Address & 0x00FF);

        case 0x03:
            return static_cast<uint8_t>((regs.c64Address >> 8) & 0x00FF);

        case 0x04:
            return static_cast<uint8_t>(regs.reuAddressLo & 0x00FF);

        case 0x05:
            return static_cast<uint8_t>((regs.reuAddressLo >> 8) & 0x00FF);

        case 0x06:
            return static_cast<uint8_t>(regs.reuBank |static_cast<uint8_t>(~bankRegisterMask()));

        case 0x07:
            return static_cast<uint8_t>(regs.transferLen & 0x00FF);

        case 0x08:
            return static_cast<uint8_t>((regs.transferLen >> 8) & 0x00FF);

        case 0x09:
            return static_cast<uint8_t>(regs.irqMask | IRQ_UNUSED_MASK);

        case 0x0A:
            return static_cast<uint8_t>(regs.addressControl | ACR_UNUSED_MASK);

        default:
            return 0xFF;
    }
}

void REU::writeIO(uint16_t address, uint8_t value)
{
    if (ownsDMABus())
        return;

    const uint8_t reg = static_cast<uint8_t>(address & 0x1F);

    switch (reg)
    {
        case 0x00: // Status Register $DF00
        {
            // Register is read-only
            break;
        }

        case 0x01: // Command Register $DF01
        {
            // A subsequent CPU command can replace a
            // request that has not yet acquired the bus.
            if (isDMARequested())
            {
                dmaState = DMATransferState{};
                dmaInProgress = false;
            }

            regs.command = value;

            if ((regs.command & CR_EXECUTE) && (regs.command & CR_IMMEDIATE))
                startTransfer();

            break;
        }

        case 0x02: // C64 Address Low $DF02
            regs.c64Address = shadowRegs.c64Address = static_cast<uint16_t>((shadowRegs.c64Address & 0xFF00) | value);
            break;

        case 0x03: // C64 Address High $DF03
            regs.c64Address = shadowRegs.c64Address = static_cast<uint16_t>((shadowRegs.c64Address & 0x00FF)
                                                                            |(static_cast<uint16_t>(value) << 8));
            break;

        case 0x04: // REU Address Low $DF04
            regs.reuAddressLo = shadowRegs.reuAddressLo = static_cast<uint16_t>((shadowRegs.reuAddressLo & 0xFF00) | value);
            break;

        case 0x05: // REU Address High $DF05
            regs.reuAddressLo = shadowRegs.reuAddressLo = static_cast<uint16_t>((shadowRegs.reuAddressLo & 0x00FF)
                                                                                |(static_cast<uint16_t>(value) << 8));
            break;

        case 0x06: // REU Bank $DF06
            regs.reuBank = shadowRegs.reuBank = static_cast<uint8_t>(value & bankRegisterMask());
            break;

        case 0x07: // Transfer Length Low $DF07
            regs.transferLen = shadowRegs.transferLen = static_cast<uint16_t>((shadowRegs.transferLen & 0xFF00) | value);
            break;

        case 0x08: // Transfer Length High $DF08
            regs.transferLen = shadowRegs.transferLen = static_cast<uint16_t>((shadowRegs.transferLen & 0x00FF)
                                                                              |(static_cast<uint16_t>(value) << 8));
            break;

        case 0x09: // IRQ Mask $DF09
            regs.irqMask = value;
            updateIRQStatus();
            break;

        case 0x0A: // Address Control $DF0A
            regs.addressControl = value;
            break;

        default:
            break;
    }
}

void REU::setModel(REUModel reuModel)
{
    const std::size_t bytes = bytesForREUModel(reuModel);

    // Allocate before modifying the existing REU.
    std::vector<uint8_t> newRAM(bytes, 0x00);

    ram.swap(newRAM);
    model = reuModel;

    reset();
}

void REU::triggerFF00()
{
    if (!isEnabled() || dmaInProgress)
        return;

    const bool executeRequested = (regs.command & CR_EXECUTE) != 0;
    const bool immediateMode = (regs.command & CR_IMMEDIATE) != 0;

    if (executeRequested && !immediateMode)
        startTransfer();
}

uint8_t REU::baseStatusForModel() const
{
    switch (model)
    {
        case REUModel::Commodore1764:
        case REUModel::Commodore1750:
        case REUModel::Custom1M:
        case REUModel::Custom2M:
        case REUModel::Custom4M:
        case REUModel::Custom8M:
        case REUModel::Custom16M:
            return SR_SIZE_FLAG;

        case REUModel::Commodore1700:
        case REUModel::None:
        default:
            return 0x00;
    }
}

uint32_t REU::reuAddress() const
{
    return (static_cast<uint32_t>(regs.reuBank) << 16) |
           static_cast<uint32_t>(regs.reuAddressLo);
}

uint32_t REU::maskedREUAddress() const
{
    if (ram.empty())
        return 0;

    switch (model)
    {
        case REUModel::Commodore1700:
            return reuAddress() & 0x1FFFFu;

        case REUModel::Commodore1764:
        case REUModel::Commodore1750:
            return reuAddress() & 0x7FFFFu;

        default:
            return reuAddress() & static_cast<uint32_t>(ram.size() - 1);
    }
}

uint32_t REU::transferLengthBytes() const
{
    return regs.transferLen == 0 ? 0x10000u
                                 : static_cast<uint32_t>(regs.transferLen);
}

bool REU::shouldIncrementC64Address() const
{
    return (regs.addressControl & ACR_FIX_C64) == 0;
}

bool REU::shouldIncrementREUAddress() const
{
    return (regs.addressControl & ACR_FIX_REU) == 0;
}

void REU::incrementREUAddress()
{
    const uint32_t address = reuAddress();

    // Preserve the external bank latch on expanded REUs.
    const uint32_t upperBank = address & 0xF80000u;

    // The REC controls the lower 19 address bits.
    uint32_t nextAddress = (address & 0x7FFFFu) + 1;

    // Apply the model-specific counter boundary.
    if (nextAddress == addressWrapBoundary())
        nextAddress = 0;

    const uint32_t newAddress = upperBank | nextAddress;

    regs.reuAddressLo = static_cast<uint16_t>(newAddress & 0xFFFFu);
    regs.reuBank = static_cast<uint8_t>((newAddress >> 16) & bankRegisterMask());
}

void REU::updateIRQStatus()
{
    regs.status &= static_cast<uint8_t>(~SR_IRQ_PENDING);

    const bool irqEnabled =
        (regs.irqMask & IRQ_ENABLE) != 0;

    const bool endOfBlockIrq =
        ((regs.irqMask & IRQ_END_OF_BLOCK) != 0) &&
        ((regs.status & SR_END_OF_BLOCK) != 0);

    const bool verifyErrorIrq =
        ((regs.irqMask & IRQ_VERIFY_ERROR) != 0) &&
        ((regs.status & SR_VERIFY_ERROR) != 0);

    const bool pending = irqEnabled && (endOfBlockIrq || verifyErrorIrq);

    if (pending)
        regs.status |= SR_IRQ_PENDING;

    if (irq)
    {
        if (pending)
            irq->raiseIRQ(IRQLine::REU);
        else
            irq->clearIRQ(IRQLine::REU);
    }
}

void REU::startTransfer()
{
    if (!isEnabled() || !bus || dmaInProgress)
        return;

    dmaState = DMATransferState{};

    dmaState.phase = DMAPhase::Requested;
    dmaState.transferType = regs.command & CR_TRANSFER_MASK;
    dmaState.remaining = transferLengthBytes();

    dmaInProgress = true;
}

void REU::initializeDMAState()
{
    dmaState = DMATransferState{};
    dmaState.phase = DMAPhase::Transfer;
    dmaState.transferType = regs.command & CR_TRANSFER_MASK;
    dmaState.remaining = transferLengthBytes();
}

void REU::finishTransfer()
{
    if (dmaState.verifyFailed)
        regs.status |= SR_VERIFY_ERROR;

    if (dmaState.endOfBlock)
        regs.status |= SR_END_OF_BLOCK;

    regs.transferLen = static_cast<uint16_t>(dmaState.remaining == 0 ? 1 : dmaState.remaining);

    // Preserve the REU-to-C64 prefetch behavior.
    if (dmaState.transferType == 0x01)
        floatingBusValue = readREUMemory(maskedREUAddress());

    restoreAutoloadRegisters();

    // Clear the execution request when DMA completes.
    regs.command &= static_cast<uint8_t>(~CR_EXECUTE);

    // Disable the deferred $FF00 trigger.
    regs.command |= CR_IMMEDIATE;

    dmaState.phase = DMAPhase::Idle;

    // Release ownership of the system bus.
    dmaInProgress = false;

    updateIRQStatus();
}

std::string REU::dumpIRQStatus() const
{
    auto yn = [](bool v)
    {
        return v ? "Y" : "N";
    };

    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    const bool irqEnabled =
        (regs.irqMask & IRQ_ENABLE) != 0;

    const bool eobIrqEnabled =
        (regs.irqMask & IRQ_END_OF_BLOCK) != 0;

    const bool verifyIrqEnabled =
        (regs.irqMask & IRQ_VERIFY_ERROR) != 0;

    const bool endOfBlock =
        (regs.status & SR_END_OF_BLOCK) != 0;

    const bool verifyError =
        (regs.status & SR_VERIFY_ERROR) != 0;

    const bool pending =
        (regs.status & SR_IRQ_PENDING) != 0;

    const bool wouldAssert =
        irqEnabled &&
        ((eobIrqEnabled && endOfBlock) ||
         (verifyIrqEnabled && verifyError));

    out << "REU IRQ:\n";

    if (!isEnabled())
    {
        out << "  REU:             disabled\n";
        return out.str();
    }

    out << "  Status pending:  " << yn(pending) << "\n";
    out << "  IRQ line:        " << (wouldAssert ? "active" : "inactive") << "\n";

    out << "  IRQ mask:        $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(regs.irqMask)
        << std::dec << "\n";

    out << "  IRQ enable:      " << yn(irqEnabled) << "\n";
    out << "  EOB IRQ enable:  " << yn(eobIrqEnabled) << "\n";
    out << "  Verify IRQ en:   " << yn(verifyIrqEnabled) << "\n";

    out << "\nSources:\n";
    out << "  End of block:    " << yn(endOfBlock) << "\n";
    out << "  Verify error:    " << yn(verifyError) << "\n";

    return out.str();
}

std::string REU::dumpStatus() const
{
    auto yn = [](bool v)
    {
        return v ? "Y" : "N";
    };

    std::stringstream out;

    out << "REU: " << (isEnabled() ? "Enabled" : "Disabled") << "\n";

    if (!isEnabled())
    {
        out << "Model: " << displayNameForREUModel(model) << "\n";
        out << "Size:  " << displaySizeForREUModel(model) << "\n";
        return out.str();
    }

    out << "Model: " << displayNameForREUModel(model) << "\n";
    out << "Size:  " << displaySizeForREUModel(model) << "\n";

    if (!ram.empty())
    {
        const uint32_t maxAddr = static_cast<uint32_t>(ram.size() - 1);

        out << "RAM:   $000000-$"
            << std::hex << std::uppercase
            << std::setw(6) << std::setfill('0')
            << maxAddr
            << std::dec << "\n";
    }

    out << "\nStatus:\n";

    out << "  $DF00 Status:  $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(regs.status)
        << std::dec
        << "  size="      << yn((regs.status & SR_SIZE_FLAG) != 0)
        << " verifyErr=" << yn((regs.status & SR_VERIFY_ERROR) != 0)
        << " endBlock="  << yn((regs.status & SR_END_OF_BLOCK) != 0)
        << " irq="       << yn((regs.status & SR_IRQ_PENDING) != 0)
        << "\n";

    out << "  $DF01 Command: $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(regs.command)
        << std::dec
        << "  execute=" << yn((regs.command & CR_EXECUTE) != 0)
        << " type=" << transferTypeName(regs.command)
        << " autoload=" << yn((regs.command & CR_AUTOLOAD) != 0)
        << "\n";

    out << "\nTransfer:\n";

    out << "  C64 address:   $"
        << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
        << static_cast<int>(regs.c64Address)
        << std::dec << "\n";

    out << "  REU address:   $"
        << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
        << reuAddress()
        << std::dec << "\n";

    out << "  Length:        $"
        << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
        << static_cast<int>(regs.transferLen)
        << std::dec
        << " / " << transferLengthBytes() << " bytes\n";

    out << "\nControl:\n";

    out << "  IRQ mask:      $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(regs.irqMask)
        << std::dec
        << "  irqEnable=" << yn((regs.irqMask & IRQ_ENABLE) != 0)
        << " eobIrq="    << yn((regs.irqMask & IRQ_END_OF_BLOCK) != 0)
        << " verifyIrq=" << yn((regs.irqMask & IRQ_VERIFY_ERROR) != 0)
        << "\n";

    out << "  Addr control:  $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(regs.addressControl)
        << std::dec
        << "  incC64=" << yn(shouldIncrementC64Address())
        << " incREU=" << yn(shouldIncrementREUAddress())
        << "\n";

    return out.str();
}

std::string REU::dumpRegs() const
{
    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    auto hex2 = [](uint8_t value)
    {
        std::stringstream ss;
        ss << std::hex << std::uppercase
           << std::setw(2) << std::setfill('0')
           << static_cast<int>(value);
        return ss.str();
    };

    const uint8_t df00 = regs.status;
    const uint8_t df01 = regs.command;

    const uint8_t df02 = static_cast<uint8_t>(regs.c64Address & 0x00FF);
    const uint8_t df03 = static_cast<uint8_t>((regs.c64Address >> 8) & 0x00FF);

    const uint8_t df04 = static_cast<uint8_t>(regs.reuAddressLo & 0x00FF);
    const uint8_t df05 = static_cast<uint8_t>((regs.reuAddressLo >> 8) & 0x00FF);
    const uint8_t df06 = regs.reuBank;

    const uint8_t df07 = static_cast<uint8_t>(regs.transferLen & 0x00FF);
    const uint8_t df08 = static_cast<uint8_t>((regs.transferLen >> 8) & 0x00FF);

    const uint8_t df09 = regs.irqMask;
    const uint8_t df0A = regs.addressControl;

    out << "REU Registers:\n"
        << "  DF00=$" << hex2(df00)
        << " DF01=$" << hex2(df01)
        << " DF02=$" << hex2(df02)
        << " DF03=$" << hex2(df03)
        << "\n"
        << "  DF04=$" << hex2(df04)
        << " DF05=$" << hex2(df05)
        << " DF06=$" << hex2(df06)
        << " DF07=$" << hex2(df07)
        << "\n"
        << "  DF08=$" << hex2(df08)
        << " DF09=$" << hex2(df09)
        << " DF0A=$" << hex2(df0A)
        << "\n";

    return out.str();
}

std::string REU::dumpRAM(uint32_t address, uint32_t count) const
{
    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    if (count == 0)
        count = 16;

    // Keep accidental huge dumps from flooding the monitor.
    if (count > 256)
        count = 256;

    const uint32_t ramSize = static_cast<uint32_t>(ram.size());
    const uint32_t start   = address % ramSize;

    out << "REU RAM dump from $"
        << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
        << start
        << std::dec
        << ", " << count << " bytes:\n";

    for (uint32_t offset = 0; offset < count; offset += 16)
    {
        const uint32_t lineCount = std::min<uint32_t>(16, count - offset);
        const uint32_t lineAddr  = (start + offset) % ramSize;

        out << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
            << lineAddr
            << ": ";

        // Hex bytes
        for (uint32_t i = 0; i < 16; ++i)
        {
            if (i < lineCount)
            {
                const uint32_t ramAddr = (start + offset + i) % ramSize;
                out << std::setw(2) << std::setfill('0')
                    << static_cast<int>(ram[ramAddr])
                    << " ";
            }
            else
            {
                out << "   ";
            }
        }

        out << " ";

        // ASCII preview
        for (uint32_t i = 0; i < lineCount; ++i)
        {
            const uint32_t ramAddr = (start + offset + i) % ramSize;
            const uint8_t ch = ram[ramAddr];

            if (ch >= 32 && ch <= 126)
                out << static_cast<char>(ch);
            else
                out << ".";
        }

        out << "\n";
    }

    return out.str();
}

std::string REU::clearRAM()
{
    std::stringstream out;

    if (!isEnabled())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    std::fill(ram.begin(), ram.end(), 0x00);

    out << "REU RAM cleared: " << displaySizeForREUModel(model) << "\n";
    return out.str();
}

std::string REU::fillRAM(uint32_t address, uint32_t count, uint8_t value)
{
    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    if (count == 0)
        count = 1;

    const uint32_t ramSize = static_cast<uint32_t>(ram.size());
    const uint32_t startAddress = address % ramSize;

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t ramAddress = (startAddress + i) % ramSize;
        ram[ramAddress] = value;
    }

    const uint32_t endAddress = (startAddress + count - 1) % ramSize;

    out << "Filled REU RAM $"
        << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
        << startAddress
        << "-$"
        << std::setw(6) << std::setfill('0')
        << endAddress
        << " with $"
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(value)
        << std::dec
        << "\n";

    return out.str();
}

std::string REU::peekRAM(uint32_t address) const
{
    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    const uint32_t ramSize = static_cast<uint32_t>(ram.size());
    const uint32_t maskedAddress = address % ramSize;
    const uint8_t value = ram[maskedAddress];

    out << "REU[$"
        << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
        << maskedAddress
        << "] = $"
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(value)
        << std::dec
        << "\n";

    return out.str();
}

std::string REU::pokeRAM(uint32_t address, uint8_t value)
{
    std::stringstream out;

    if (!isEnabled() || ram.empty())
    {
        out << "REU RAM unavailable - REU disabled\n";
        return out.str();
    }

    const uint32_t ramSize = static_cast<uint32_t>(ram.size());
    const uint32_t maskedAddress = address % ramSize;

    ram[maskedAddress] = value;

    out << "Updated $"
        << std::hex << std::uppercase << std::setw(6) << std::setfill('0')
        << maskedAddress
        << " with value: $"
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(value)
        << std::dec
        << "\n";
    return out.str();
}

std::string REU::selfTest()
{
    std::stringstream out;

    auto passFail = [](bool pass)
    {
        return pass ? "PASS" : "FAIL";
    };

    bool allPass = true;

    out << "REU self-test:\n";

    const bool enabled = isEnabled() && bus != nullptr;
    out << "  Enabled:                       " << passFail(enabled) << "\n";

    if (!enabled)
    {
        out << "\nResult: FAIL - REU is disabled or memory is not attached\n";
        return out.str();
    }

    if (dmaInProgress)
    {
        out << "\nResult: FAIL - DMA transfer already active\n";
        return out.str();
    }

    // Save current REU register state so the test does not leave the monitor dirty.
    const REURegisters savedRegs = regs;

    // Safe scratch locations.
    constexpr uint16_t C64_BASE = 0x2000;
    constexpr uint32_t REU_BASE = 0x000100;

    const uint8_t savedFloatingBusValue = floatingBusValue;
    const DMATransferState savedDMAState = dmaState;

    uint8_t savedREU[0x40] = {};

    for (uint32_t i = 0; i < 0x40; ++i)
        savedREU[i] = ram[REU_BASE + i];

    // Save original C64 RAM bytes used by the test.
    uint8_t savedC64[16] = {};
    for (uint16_t i = 0; i < 16; ++i)
        savedC64[i] = bus->readForDMA(static_cast<uint16_t>(C64_BASE + i));

    auto restore = [&]()
    {
        for (uint16_t i = 0; i < 16; ++i)
            bus->writeForDMA(static_cast<uint16_t>(C64_BASE + i), savedC64[i]);

        regs = savedRegs;

        for (uint32_t i = 0; i < 0x40; ++i)
            ram[REU_BASE + i] = savedREU[i];

        floatingBusValue = savedFloatingBusValue;
        dmaState = savedDMAState;
        dmaInProgress = false;

        updateIRQStatus();
    };

    auto setupTransfer = [&](uint16_t c64Addr, uint32_t reuAddr, uint16_t length, uint8_t command)
    {
        regs.c64Address = c64Addr;

        regs.reuAddressLo = static_cast<uint16_t>(reuAddr & 0xFFFFu);

        regs.reuBank = static_cast<uint8_t>((reuAddr >> 16) & bankRegisterMask());

        regs.transferLen = length;
        regs.addressControl = 0x00;
        regs.command = command;

        // Isolate status flags between diagnostic tests.
        regs.status &= static_cast<uint8_t>(~SR_DYNAMIC_MASK);

        updateIRQStatus();

        startTransfer();

        // The monitor is paused, so execute diagnostic
        // DMA cycles directly.
        while (dmaInProgress)
            tickDMA();
    };

    // ------------------------------------------------------------
    // 1. Single-byte C64 -> REU -> C64 roundtrip
    // ------------------------------------------------------------
    bus->writeForDMA(C64_BASE, 0x5A);

    setupTransfer(C64_BASE, REU_BASE, 1, CR_EXECUTE | 0x00); // C64->REU

    bus->writeForDMA(C64_BASE, 0x00);

    setupTransfer(C64_BASE, REU_BASE, 1, CR_EXECUTE | 0x01); // REU->C64

    const bool roundTripPass = bus->readForDMA(C64_BASE) == 0x5A;
    allPass &= roundTripPass;

    out << "  C64->REU / REU->C64 roundtrip: "
        << passFail(roundTripPass) << "\n";

    // ------------------------------------------------------------
    // 2. 4-byte block transfer
    // ------------------------------------------------------------
    bus->writeForDMA(C64_BASE + 0, 0x11);
    bus->writeForDMA(C64_BASE + 1, 0x22);
    bus->writeForDMA(C64_BASE + 2, 0x33);
    bus->writeForDMA(C64_BASE + 3, 0x44);

    setupTransfer(C64_BASE, REU_BASE + 0x10, 4, CR_EXECUTE | 0x00); // C64->REU

    bus->writeForDMA(C64_BASE + 0, 0x00);
    bus->writeForDMA(C64_BASE + 1, 0x00);
    bus->writeForDMA(C64_BASE + 2, 0x00);
    bus->writeForDMA(C64_BASE + 3, 0x00);

    setupTransfer(C64_BASE, REU_BASE + 0x10, 4, CR_EXECUTE | 0x01); // REU->C64

    const bool blockPass =
        bus->readForDMA(C64_BASE + 0) == 0x11 &&
        bus->readForDMA(C64_BASE + 1) == 0x22 &&
        bus->readForDMA(C64_BASE + 2) == 0x33 &&
        bus->readForDMA(C64_BASE + 3) == 0x44;

    allPass &= blockPass;

    out << "  4-byte block transfer:         "
        << passFail(blockPass) << "\n";

    // ------------------------------------------------------------
    // 3. Swap
    // ------------------------------------------------------------
    bus->writeForDMA(C64_BASE + 4, 0xAA);

    // Put $55 into REU at REU_BASE + $20 using a normal store.
    bus->writeForDMA(C64_BASE + 5, 0x55);
    setupTransfer(C64_BASE + 5, REU_BASE + 0x20, 1, CR_EXECUTE | 0x00);

    // Swap C64[$2004] with REU[$000120]
    setupTransfer(C64_BASE + 4, REU_BASE + 0x20, 1, CR_EXECUTE | 0x02);

    const uint32_t swapReuAddr = (REU_BASE + 0x20) % static_cast<uint32_t>(ram.size());

    const bool swapPass = (bus->readForDMA(C64_BASE + 4) == 0x55) && (ram[swapReuAddr] == 0xAA);

    allPass &= swapPass;

    out << "  Swap:                          "
        << passFail(swapPass) << "\n";

    // ------------------------------------------------------------
    // 4. Verify match
    // ------------------------------------------------------------
    bus->writeForDMA(C64_BASE + 6, 0x77);
    setupTransfer(C64_BASE + 6, REU_BASE + 0x30, 1, CR_EXECUTE | 0x00); // store matching byte

    setupTransfer(C64_BASE + 6, REU_BASE + 0x30, 1, CR_EXECUTE | 0x03); // verify

    const bool verifyMatchPass =
        (regs.status & SR_VERIFY_ERROR) == 0 &&
        (regs.status & SR_END_OF_BLOCK) != 0;

    allPass &= verifyMatchPass;

    out << "  Verify match:                  "
        << passFail(verifyMatchPass) << "\n";

    // ------------------------------------------------------------
    // 5. Verify mismatch
    // ------------------------------------------------------------
    bus->writeForDMA(C64_BASE + 6, 0x88);

    setupTransfer(C64_BASE + 6, REU_BASE + 0x30, 1, CR_EXECUTE | 0x03); // verify mismatch

    const bool verifyMismatchPass = (regs.status & SR_VERIFY_ERROR) != 0;

    allPass &= verifyMismatchPass;

    out << "  Verify mismatch:               "
        << passFail(verifyMismatchPass) << "\n";

    restore();

    out << "\nResult: " << (allPass ? "PASS" : "FAIL") << "\n";

    return out.str();
}

REU::REURegisterDebugSnapshot REU::getRegisterDebugSnapshot() const
{
    REURegisterDebugSnapshot view;

    view.enabled = isEnabled();
    view.model = model;
    view.ramSize = static_cast<uint32_t>(ram.size());

    // Hardware-visible registers without side effects
    for (size_t i = 0; i < view.registers.size(); ++i)
        view.registers[i] = peekIO(static_cast<uint16_t>(0xDF00 + i));

    // Live registers
    view.c64Address = regs.c64Address;
    view.reuAddress = reuAddress();
    view.transferLength = regs.transferLen;
    view.transferLengthBytes = transferLengthBytes();

    // Shadow registers
    view.shadowC64Address = shadowRegs.c64Address;

    view.shadowREUAddress = (static_cast<uint32_t>(shadowRegs.reuBank) << 16) | shadowRegs.reuAddressLo;

    view.shadowTransferLength = shadowRegs.transferLen;

    // Internal DMA state
    view.dmaInProgress = isDMAInProgress();
    view.dmaRequested = isDMARequested();
    view.ownsDMABus = ownsDMABus();

    view.dmaPhase = static_cast<uint8_t>(dmaState.phase);
    view.transferType = dmaState.transferType;
    view.remaining = dmaState.remaining;

    view.verifyFailed = dmaState.verifyFailed;
    view.endOfBlock = dmaState.endOfBlock;

    return view;
}

const char* REU::transferTypeName(uint8_t command)
{
    switch (command & CR_TRANSFER_MASK)
    {
        case 0x00:
            return "C64->REU";

        case 0x01:
            return "REU->C64";

        case 0x02:
            return "SWAP";

        case 0x03:
            return "VERIFY";

        default:
            return "?";
    }
}

void REU::completeDMAByte()
{
    if (shouldIncrementC64Address())
        regs.c64Address = static_cast<uint16_t>(regs.c64Address + 1);

    if (shouldIncrementREUAddress())
        incrementREUAddress();

    --dmaState.remaining;

    // Transfer completed.
    if (dmaState.remaining == 0)
    {
        dmaState.endOfBlock = true;
        finishTransfer();
        return;
    }

    // Verify failed before the final byte.
    if (dmaState.verifyFailed)
    {
        dmaState.phase = DMAPhase::VerifyExtraCycle;
        return;
    }

    // Continue processing the next byte.
    dmaState.phase = DMAPhase::Transfer;
}

uint8_t REU::readREUMemory(uint32_t address) const
{
    if (address >= ram.size())
        return floatingBusValue;

    return ram[address];
}

void REU::writeREUMemory(uint32_t address, uint8_t value)
{
    // Ignore writes to addresses without physical DRAM.
    if (address >= ram.size())
        return;

    ram[address] = value;
}

void REU::restoreAutoloadRegisters()
{
    if ((regs.command & CR_AUTOLOAD) == 0)
        return;

    regs.c64Address   = shadowRegs.c64Address;
    regs.reuAddressLo = shadowRegs.reuAddressLo;
    regs.reuBank      = shadowRegs.reuBank;
    regs.transferLen  = shadowRegs.transferLen;
}

uint8_t REU::bankRegisterMask() const
{
    switch (model)
    {
        case REUModel::Commodore1700:
        case REUModel::Commodore1764:
        case REUModel::Commodore1750:
            return RB_BANK_MASK_512K;

        case REUModel::Custom1M:
        case REUModel::Custom2M:
        case REUModel::Custom4M:
        case REUModel::Custom8M:
        case REUModel::Custom16M:
            return 0xFF;

        case REUModel::None:
        default:
            return 0x00;
    }
}

uint32_t REU::addressWrapBoundary() const
{
    switch (model)
    {
        case REUModel::Commodore1700:
            return 0x20000u; // 128 KB

        default:
            return 0x80000u; // 512 KB
    }
}
