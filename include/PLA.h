// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PLA_H
#define PLA_H

// Forward declarations
class CPU;
class TraceManager;
class Vic;

#include <array>
#include <cstdint>
#include <iostream>
#include "Cartridge.h"

class PLA
{
    public:
        PLA();
        virtual ~PLA();

        enum memoryBank
        {
            RAM,
            KERNAL_ROM,
            BASIC_ROM,
            CHARACTER_ROM,
            CARTRIDGE_LO,
            CARTRIDGE_HI,
            CARTRIDGE_HI_E000,
            IO,
            UNMAPPED
        };

        struct memoryAccessInfo
        {
            memoryBank bank;
            uint16_t offset;
        };

        inline void attachCartridgeInstance(Cartridge* instance) { cart = instance; }
        inline void attachCPUInstance(CPU* instance) { cpu = instance; }
        inline void attachTraceManagerInstance(TraceManager* instance) { traceMgr = instance; }
        inline void attachVICInstance(Vic* instance) { vic = instance; }

        // Standard reset routine
        void reset();

        // Allow memory class to query PLA for current status
        memoryAccessInfo getMemoryAccess(uint16_t address);

        memoryAccessInfo peekMemoryAccess(uint16_t address) const;

        // Memory control register getters
        bool getLORAM() const { return loram; }
        bool getHIRAM() const { return hiram; }
        bool getCHAREN() const { return charen; }

        // Cartridge setter
        void setCartridgeAttached(bool flag) { cartridgeAttached = flag; }

        // Getters
        bool getExROMLine() const { return exROMLine; }
        bool getGameLine() const { return gameLine; }

        // Memory control register
        uint8_t getMemoryControlRegister() const { return memoryControlRegister; }
        void updateMemoryControlRegister(uint8_t value);

        // Cartridge attached types
        bool is8K() const; // GAME=1, EXROM=0
        bool is16K() const; // GAME=0, EXROM=0
        bool isUltimax()const; // GAME=0, EXROM=1

        // ML Monitor API
        std::string describeAddress(uint16_t addr);
        std::string describeMode();

        struct PLARegisterDebugSnapshot
        {
            uint8_t memoryControl = 0;
            uint8_t modeIndex = 0;

            bool loram = false;
            bool hiram = false;
            bool charen = false;

            bool game = true;
            bool exrom = true;

            bool cartridgeAttached = false;
            bool gameKillerOverride = false;

            std::array<const char*, 16> banks{};
        };

        PLARegisterDebugSnapshot getRegisterDebugSnapshot() const;

    private:
        // Non-owning pointers
        Cartridge* cart;
        CPU* cpu;
        TraceManager* traceMgr;
        Vic* vic;

        // ROM constants
        static const uint16_t CHAR_ROM_START = 0xD000;
        static const uint16_t CHAR_ROM_END = 0xDFFF;

        // Memory lines
        bool loram;
        bool hiram;
        bool charen;

        // Cartridge lines
        bool exROMLine;
        bool gameLine;

        // Keep track of a cartridge "inserted"
        bool cartridgeAttached;

        // Memory control register $0001
        uint8_t memoryControlRegister;

        // Tracing
        uint8_t lastModeIndex;
        bool lastloram;
        bool lasthiram;
        bool lastcharen;
        bool lastexROMLine;
        bool lastgameLine;

        // Cached PLA mapping for sixteen 4 KB CPU address regions.
        std::array<memoryBank, 16> bankCache{};

        // The mode for which the cache was last built.
        uint8_t cachedModeIndex;

        // Game Killer requires a mapping different from normal Ultimax.
        bool cachedGameKillerOverride;

        // Whether the cache contains valid entries.
        bool bankCacheValid;

        memoryBank resolveBank(uint16_t address) const;
        memoryBank resolveBank(uint16_t address, bool gameSignal, bool exROMSignal) const;

        static const char* bankToString(PLA::memoryBank bank);

        void rebuildBankCache(uint8_t modeIndex, bool gameKillerOverride);
};

#endif // PLA_H
