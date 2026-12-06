// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MPS803_H
#define MPS803_H

#include "Printer/Printer.h"

class MPS803 : public Printer
{
    public:
        explicit MPS803(int deviceNumber = 4);
        ~MPS803() override;

        // Printer interface
        void reset() override;
        void receiveByte(uint8_t value) override;

        // Printer identification
        const char* getPrinterModelName() const noexcept override;

        // Printer specifications
        static constexpr int CHARACTERS_PER_LINE = 80;
        static constexpr int DOT_MATRIX_PINS = 7;
        static constexpr int CHARACTERS_PER_SECOND = 60;

        // Initial virtual paper configuration
        static constexpr int PRINTABLE_WIDTH = 480;
        static constexpr int PAGE_HEIGHT = 792;
};

#endif // MPS803_H
