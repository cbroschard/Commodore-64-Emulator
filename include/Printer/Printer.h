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
#include "Printer/PrinterCharset.h"
#include "Printer/PrinterOutput.h"

class Printer : public IECDevice, public Peripheral
{
    public:
        Printer(int devicenumber, int paperWidth, int paperHeight);
        virtual ~Printer();

        // Peripheral interface
        void reset() override;

        // Cycle-timed IEC processing
        void tick(double elapsedMicroseconds);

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

        // Character ROM interface
        virtual bool loadROM(const std::string& path) = 0;

        // Character set access
        const PrinterCharset& getCharset() const;
        bool isROMLoaded() const;

    protected:
        PrinterOutput output;
        PrinterCharset charset;

        std::vector<uint8_t> printBuffer;

        bool online;

        bool iecAtnLow;
        bool iecClkLow;
        bool iecDataLow;

    private:
        // IEC timing in microseconds.
        static constexpr double ATN_SETTLE_TIME = 100.0;
        static constexpr double EOI_TIMEOUT = 200.0;
        static constexpr double EOI_RESPONSE_TIME = 60.0;

        enum class IECReceiveState : uint8_t
        {
            Idle,
            AttentionDelay,
            WaitClockLow,
            WaitClockRelease,
            ReadyForData,
            EOIResponse,
            WaitAfterEOI,
            ReceiveBit,
            WaitBitEnd,
            Ignore
        };

        IECReceiveState receiveState;

        double iecElapsedTime;

        bool attentionActive;
        bool attentionAddressReceived;
        bool endOfInformation;

        // IEC protocol helpers
        void beginAttention();
        void endAttention();
        void resetIECReceiver();

        bool processIECCommand(uint8_t command);
        bool processReceivedByte(uint8_t value);

        // Virtual paper access
        PrinterOutput& getOutput();
        const PrinterOutput& getOutput() const;
};

#endif // PRINTER_H
