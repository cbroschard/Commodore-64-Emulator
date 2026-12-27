// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef REU_H
#define REU_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <iomanip>
#include <vector>
#include "Common/REUModel.h"
#include "StateReader.h"
#include "StateWriter.h"

class Bus;
class CPU;
class DataBusLatch;
class IRQLine;

class REU
{
    public:
        REU();
        virtual ~REU();

        inline void attachBusInstance(Bus* instance) { bus = instance; }
        inline void attachCPUInstance(CPU* instance) { cpu = instance; }
        inline void attachDataBusLatchInstance(DataBusLatch* instance) { dataBus = instance; }
        inline void attachIRQLineInstance(IRQLine* instance) { irq = instance; }

        void saveState(StateWriter& wrtr) const;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr);

        void reset();

        void tickDMA();

        uint8_t readIO(uint16_t addr);
        uint8_t peekIO(uint16_t address) const;
        void writeIO(uint16_t addr, uint8_t value);

        inline bool isEnabled() const    { return model != REUModel::None && !ram.empty(); }
        inline bool isDMAInProgress() const { return dmaInProgress; }
        inline bool isDMARequested() const { return dmaState.phase == DMAPhase::Requested; }
        inline bool ownsDMABus() const { return dmaInProgress && dmaState.phase != DMAPhase::Requested; }
        inline REUModel getModel() const { return model; }
        void setModel(REUModel reuModel);

        void triggerFF00();

        // ML Monitor
        std::string dumpIRQStatus() const;
        std::string dumpStatus() const;
        std::string dumpRegs() const;
        std::string dumpRAM(uint32_t address, uint32_t count = 16) const;
        std::string clearRAM();
        std::string fillRAM(uint32_t address, uint32_t count, uint8_t value);
        std::string peekRAM(uint32_t address) const;
        std::string pokeRAM(uint32_t address, uint8_t value);
        std::string selfTest();

        struct REURegisterDebugSnapshot
        {
            bool enabled = false;

            REUModel model = REUModel::None;
            uint32_t ramSize = 0;

            std::array<uint8_t, 0x0B> registers{};

            // Live transfer registers
            uint16_t c64Address = 0;
            uint32_t reuAddress = 0;
            uint16_t transferLength = 0;
            uint32_t transferLengthBytes = 0;

            // Shadow registers
            uint16_t shadowC64Address = 0;
            uint32_t shadowREUAddress = 0;
            uint16_t shadowTransferLength = 0;

            // DMA state
            bool dmaInProgress = false;
            bool dmaRequested = false;
            bool ownsDMABus = false;

            uint8_t dmaPhase = 0;
            uint8_t transferType = 0;
            uint32_t remaining = 0;

            bool verifyFailed = false;
            bool endOfBlock = false;
        };

        REURegisterDebugSnapshot getRegisterDebugSnapshot() const;

    private:
        // Non-owning pointers
        Bus* bus;
        CPU* cpu;
        DataBusLatch* dataBus;
        IRQLine* irq;

        // Status Register $DF00
        static constexpr uint8_t SR_VERSION_MASK    = 0x0F; // bits 0-3
        static constexpr uint8_t SR_SIZE_FLAG       = 0x10; // bit 4
        static constexpr uint8_t SR_VERIFY_ERROR    = 0x20; // bit 5
        static constexpr uint8_t SR_END_OF_BLOCK    = 0x40; // bit 6
        static constexpr uint8_t SR_IRQ_PENDING     = 0x80; // bit 7

        // Command Register $DF01
        static constexpr uint8_t CR_TRANSFER_MASK   = 0x03; // bits 0-1
        static constexpr uint8_t CR_RESERVED_MODE   = 0x0C; // Bits 2-3
        static constexpr uint8_t CR_IMMEDIATE       = 0x10; // Bit 4
        static constexpr uint8_t CR_AUTOLOAD        = 0x20; // bit 5
        static constexpr uint8_t CR_UNUSED_40       = 0x40; // bit 6
        static constexpr uint8_t CR_EXECUTE         = 0x80; // bit 7

        // REU Bank Register $DF06
        static constexpr uint8_t RB_BANK_MASK_512K    = 0x07; // A18-A16 on stock 512 KB REU

        // IRQ Mask Register $DF09
        static constexpr uint8_t IRQ_ENABLE          = 0x80; // bit 7
        static constexpr uint8_t IRQ_END_OF_BLOCK    = 0x40; // bit 6
        static constexpr uint8_t IRQ_VERIFY_ERROR    = 0x20; // bit 5
        static constexpr uint8_t IRQ_UNUSED_MASK     = 0x1F; // bits 0-4

        // Address Control Register $DF0A
        static constexpr uint8_t ACR_FIX_C64         = 0x80; // bit 7
        static constexpr uint8_t ACR_FIX_REU         = 0x40; // bit 6
        static constexpr uint8_t ACR_UNUSED_MASK     = 0x3F; // bits 0-5

        // Status clear mask
        static constexpr uint8_t SR_DYNAMIC_MASK = SR_VERIFY_ERROR | SR_END_OF_BLOCK | SR_IRQ_PENDING;

        std::vector<uint8_t> ram;

        struct REURegisters
        {
            uint8_t status         = 0x00;
            uint8_t command        = 0x00;

            uint16_t c64Address    = 0x0000;

            uint16_t reuAddressLo  = 0x0000;
            uint8_t  reuBank       = 0x00;

            uint16_t transferLen   = 0x0000;

            uint8_t irqMask        = 0x00;
            uint8_t addressControl = 0x00;
        };

        REURegisters regs;

        struct REUShadowRegisters
        {
            uint16_t c64Address   = 0x0000;
            uint16_t reuAddressLo = 0x0000;
            uint8_t  reuBank      = 0x00;
            uint16_t transferLen  = 0xFFFF;
        };

        REUShadowRegisters shadowRegs;

        REUModel model;

        bool dmaInProgress;
        uint8_t floatingBusValue;

        enum class DMAPhase : uint8_t
        {
            Idle,
            Requested,
            Transfer,
            SwapWrite,
            VerifyExtraCycle
        };

        struct DMATransferState
        {
            DMAPhase phase = DMAPhase::Idle;

            uint8_t transferType = 0;
            uint32_t remaining = 0;

            bool verifyFailed = false;
            bool endOfBlock = false;

            // Temporary storage for two-cycle swap operations.
            uint8_t c64Value = 0;
            uint8_t reuValue = 0;
        };

        DMATransferState dmaState;

        // Helpers
        uint8_t baseStatusForModel() const;

        uint32_t reuAddress() const;
        uint32_t maskedREUAddress() const;

        uint32_t transferLengthBytes() const;

        bool shouldIncrementC64Address() const;
        bool shouldIncrementREUAddress() const;
        void incrementREUAddress();

        void updateIRQStatus();

        void startTransfer();
        void initializeDMAState();
        void finishTransfer();
        static const char* transferTypeName(uint8_t command);

        void completeDMAByte();

        uint8_t readREUMemory(uint32_t address) const;
        void writeREUMemory(uint32_t address, uint8_t value);

        void restoreAutoloadRegisters();
        uint8_t bankRegisterMask() const;
        uint32_t addressWrapBoundary() const;
};

#endif // REU_H
