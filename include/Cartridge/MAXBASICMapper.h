// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MAXBASICMAPPER_H
#define MAXBASICMAPPER_H

#include "Cartridge/CartridgeMapper.h"

class MAXBASICMapper : public CartridgeMapper
{
    public:
        MAXBASICMapper();
        virtual ~MAXBASICMapper();

        // State management
        void saveState(StateWriter& wrtr) const override;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr) override;

        void reset() override;

        uint8_t read(uint16_t address) override;
        void write(uint16_t address, uint8_t value) override;

        uint8_t peek(uint16_t address) const override;

        bool loadIntoMemory(uint8_t bank) override;

        bool applyMappingAfterLoad() override;

        bool readDrivesBus(uint16_t address) const override;
        bool cpuReadHandledByMapper(uint16_t address) const override;
        CartridgeWriteRoute cpuWriteRoute(uint16_t address) const override;

    private:
        void updateLines();
};

#endif // MAXBASICMAPPER_H
