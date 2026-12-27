// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef CIA1_H
#define CIA1_H

//Forward declarations
class Bus;
class Cassette;
class ControlPort;
class IRQLine;
class Keyboard;
class Vic;

#include <cstdint>
#include "CIA6526.h"

class CIA1 : public CIA6526
{
    public:
        CIA1();
        virtual ~CIA1();

        // Pointers
        inline void attachBusInstance(Bus* instance) { bus = instance; }
        inline void attachCassetteInstance(Cassette* instance) { cass = instance; }
        inline void attachControlPort1Instance(ControlPort* instance) { controlPort1 = instance; portBOutputChanged(getPortBOutput()); }
        inline void attachControlPort2Instance(ControlPort* instance) { controlPort2 = instance; portAOutputChanged(getPortAOutput()); }
        inline void attachIRQLineInstance(IRQLine* instance) { IRQ = instance; }
        inline void attachKeyboardInstance(Keyboard* instance) { keyb = instance; }
        inline void attachVicInstance(Vic* instance) { vic = instance; }

        // State management
        void saveState(StateWriter& wrtr) const;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr);

        // Reset everything to default
        void reset() override;

        // Light pen input sampling
        void updateLightPenInput(uint8_t sampleEndDot = 8);
        void synchronizeLightPenInput();

        // Paddles helper
        int getSelectedPotPort() const;

        // ML Monitor access
        inline bool getLightPenPB4High() const { return prevPB4High; }
        std::string dumpRegisters(const std::string& group) const override;

    protected:
        void postTimerUpdates(uint32_t cyclesElapsed) override;

        inline int getCIANumber() const override { return 1; }
        inline const char* getCIAName() const override { return "CIA1"; }

        uint8_t readPortA() override;
        uint8_t readPortB() override;

        void portAOutputChanged(uint8_t value) override;
        void portBOutputChanged(uint8_t value) override;

        void irqLineChanged(bool active) override;

        TraceManager::Stamp makeCIAStamp() const override;

    private:
        // Non-owning pointers
        Bus* bus;
        Cassette* cass;
        ControlPort* controlPort1;
        ControlPort* controlPort2;
        IRQLine* IRQ;
        Keyboard* keyb;
        Vic* vic;

        // Data ports
        uint8_t portAValue;

        uint8_t rowState; // Keyboard row state (key(s) pressed)
        uint8_t activeRow; // Keyboard active row
        int rowIndex; // Active row index

        // Cassette tape state
        bool prevReadLevel;
        bool cassetteReadLineLevel;
        bool gateWasOpenPrev;

        // Light Pen latch
        bool prevPB4High;
};

#endif // CIA1_H
