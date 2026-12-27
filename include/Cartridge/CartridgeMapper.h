// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef CARTRIDGEMAPPER_H
#define CARTRIDGEMAPPER_H

#include <cstdint>
#include <string>
#include "Common/CartridgeTypes.h"
#include "StateReader.h"
#include "StateWriter.h"

//Forward declarations
class Bus;
class Cartridge;

class CartridgeMapper
{
    public:
        CartridgeMapper();
        virtual ~CartridgeMapper();

        enum class CartRegion
        {
            ROM_8000_9FFF,
            ROM_A000_BFFF,
            ROM_E000_FFFF,
            IO1,
            IO2
        };

        virtual bool isRegionEnabled([[maybe_unused]]CartridgeMapper::CartRegion region) const { return true; }

        // State management
        virtual void saveState(StateWriter& wrtr) const = 0;
        virtual bool loadState(const StateReader::Chunk& chunk, StateReader& rdr) = 0;
        virtual bool applyMappingAfterLoad() = 0;

        // Cartridge I/O
        virtual uint8_t read(uint16_t address) = 0;
        virtual uint8_t peek(uint16_t address) const;
        virtual void write(uint16_t address, uint8_t value ) = 0;

        inline virtual void attachBusInstance(Bus* instance) { bus = instance; }
        inline virtual void attachCartridgeInstance(Cartridge* instance) { cart = instance; }

        virtual bool loadIntoMemory(uint8_t bank) = 0;

        virtual void reset() {}

        // Whether the cartridge supports loading external
        // programs while preserving its active environment.
        virtual bool supportsPRGLoading() const { return false; }

        virtual void tick(uint32_t elapsedCycles) { (void)elapsedCycles; }

        // EEPROM API
        virtual bool hasPersistence() const { return false; }
        virtual bool savePersistence([[maybe_unused]]const std::string& path) const { return false; }
        virtual bool loadPersistence([[maybe_unused]]const std::string& path) { return false; }
        virtual bool romWriteEnabled([[maybe_unused]]uint16_t address) const { return false; }
        virtual bool romReadHandledByMapper([[maybe_unused]]uint16_t address) const { return false; }

        // Open Bus
        virtual bool readDrivesBus(uint16_t address) const;

        // CPU RAM
        virtual bool cpuReadHandledByMapper(uint16_t address) const;
        virtual CartridgeWriteRoute cpuWriteRoute(uint16_t address) const;

    protected:
        Bus* bus;
        Cartridge* cart;

        // Cartridge LO/HI location constants
        static constexpr size_t CART_LO_START = 0x8000;
        static constexpr size_t CART_HI_START = 0xA000;
        static constexpr size_t CART_HI_START1 = 0xE000;

    private:

};

#endif // CARTRIDGEMAPPER_H
