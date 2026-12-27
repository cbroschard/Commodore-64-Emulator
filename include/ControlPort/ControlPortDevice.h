// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef CONTROLPORTDEVICE_H
#define CONTROLPORTDEVICE_H

#include <cstdint>
#include "Common/ControlPortDeviceType.h"

class StateReader;
class StateWriter;

class ControlPortDevice
{
    public:
        virtual ~ControlPortDevice() = default;

        // Save state interface
        virtual void saveState(StateWriter& wrtr) const = 0;
        virtual bool loadState(StateReader& rdr) = 0;

        // Device identification
        virtual ControlPortDeviceType getDeviceType() const = 0;

        // Digital input lines (active-low)
        virtual uint8_t readDigital() const { return 0xFF; }

        // Analog input lines
        virtual uint8_t readPotX() const { return 0xFF; }
        virtual uint8_t readPotY() const { return 0xFF; }

        // CIA output signal changes
        virtual void portChanged([[maybe_unused]]uint8_t value, [[maybe_unused]]uint8_t ddr) {}

        // Cycle-dependent device processing
        virtual void tick([[maybe_unused]]uint32_t cyclesElapsed) {}

        // Reset device state
        virtual void reset() {}
};

#endif // CONTROLPORTDEVICE_H
