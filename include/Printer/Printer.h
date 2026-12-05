// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PRINTER_H
#define PRINTER_H

#include <cstdint>
#include <vector>
#include "IEC/IECDevice.h"
#include "Peripheral.h"

class Printer : public IECDevice, public Peripheral
{
    public:
        Printer(int devicenumber);
        virtual ~Printer();

        // Peripheral interface
        void reset() override;

        // Incoming IEC electrical signals
        void atnChanged(bool asserted) override;
        void clkChanged(bool asserted) override;
        void dataChanged(bool asserted) override;

        // IEC protocol commands
        void onListen() override;
        void onUnListen() override;
        void onTalk() override;
        void onUnTalk() override;
        void onSecondaryAddress(uint8_t sa) override;

        // IEC electrical output states
        bool getAtnLineLow() const override;
        bool getClkLineLow() const override;
        bool getDataLineLow() const override;

        // SRQ interface
        bool getSRQAsserted() const override;
        bool isSRQAsserted() const override;
        void setSRQAsserted(bool state) override;

        // Peripheral identification
        bool isPrinter() const override { return true; }
        Printer* asPrinter() override { return this; }

        // Printer model identification
        const char* getPrinterModelName() const noexcept override = 0;

        // Printer data
        virtual void receiveByte(uint8_t value);

        // Print buffer management
        const std::vector<uint8_t>& getPrintBuffer() const;
        void clearPrintBuffer();
        bool hasPrintData() const;

        // Printer status
        void setOnline(bool enabled);
        bool isOnline() const;

    protected:
        std::vector<uint8_t> printBuffer;

        bool online;

        bool iecAtnLow;
        bool iecClkLow;
        bool iecDataLow;
};

#endif // PRINTER_H
