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
#include <string>
#include <vector>
#include "IEC/IECDevice.h"
#include "Peripheral.h"
#include "Printer/PrinterCharset.h"
#include "Printer/PrinterOutput.h"
#include "StateReader.h"
#include "StateWriter.h"

class Printer : public IECDevice, public Peripheral
{
    public:
        Printer(int devicenumber, int paperWidth, int paperHeight);
        virtual ~Printer();

        // Save-state serialization
        virtual void saveState(StateWriter& wrtr) const = 0;
        virtual bool loadState(const StateReader::Chunk& chunk, StateReader& rdr) = 0;

        // Peripheral interface
        void reset() override;

        // Cycle-timed IEC processing
        void tick(double elapsedMicroseconds);

        // Incoming IEC electrical signals
        inline void atnChanged(bool asserted) override { iecAtnLow = asserted; }
        inline void clkChanged(bool asserted) override { iecClkLow = asserted; }
        inline void dataChanged(bool asserted) override { iecDataLow = asserted; }

        // IEC protocol commands
        inline void onTalk() override { talking = false; }
        inline void onUnTalk() override { talking = false; }
        void onListen() override;
        void onUnListen() override;
        void onSecondaryAddress(uint8_t sa) override;

        // IEC electrical output states
        inline bool getAtnLineLow() const override { return assertAtn; }
        inline bool getClkLineLow() const override { return assertClk; }
        inline bool getDataLineLow() const override { return assertData; }

        // SRQ interface
        inline bool getSRQAsserted() const override { return false; }
        inline bool isSRQAsserted() const override { return false; }
        void setSRQAsserted(bool state) override;

        // Peripheral identification
        bool isPrinter() const override { return true; }
        Printer* asPrinter() override { return this; }

        // Printer model identification
        const char* getPrinterModelName() const noexcept override = 0;

        // Printer data
        virtual void receiveByte(uint8_t value);

        // Character ROM interface
        virtual bool loadROM(const std::string& path) = 0;

        // Print buffer management
        inline const std::vector<uint8_t>& getPrintBuffer() const { return printBuffer; }
        inline void clearPrintBuffer() { printBuffer.clear(); }
        inline bool hasPrintData() const { return !printBuffer.empty(); }

        // Printer status
        inline bool isOnline() const { return online; }
        void setOnline(bool enabled);

        // Character set access
        inline const PrinterCharset& getCharset() const { return charset; }
        inline bool isROMLoaded() const { return charset.isLoaded(); }

        // Virtual paper access
        inline PrinterOutput& getOutput() { return output; }
        inline const PrinterOutput& getOutput() const { return output; }

        // Paper management interface
        virtual void feedLine() = 0;
        virtual void formFeed() = 0;
        virtual void clearCurrentPage() = 0;
        virtual void clearAllPages() = 0;

        // ML Monitor
        std::string dumpIECStatus() const;

    protected:
        PrinterOutput output;
        PrinterCharset charset;

        std::vector<uint8_t> printBuffer;

        bool online;

        bool iecAtnLow;
        bool iecClkLow;
        bool iecDataLow;

        // Common printer state serialization
        void savePrinterState(StateWriter& wrtr) const;
        bool loadPrinterState(StateReader& rdr);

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
};

#endif // PRINTER_H
