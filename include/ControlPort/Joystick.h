// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef JOYSTICK_H
#define JOYSTICK_H

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include "ControlPort/ControlPortDevice.h"

class Joystick : public ControlPortDevice
{
    public:
        Joystick(int port);
        ~Joystick() override;

        enum direction
        {
            up     = 0x01,
            down   = 0x02,
            right  = 0x08,
            left   = 0x04,
            button = 0x10,
        };

        // Device identification
        inline ControlPortDeviceType getDeviceType() const override { return ControlPortDeviceType::Joystick; }

        // Save state
        void saveState(StateWriter& wrtr) const override;
        bool loadState(StateReader& rdr) override;

        // Control port device interface
        uint8_t readDigital() const override;
        void reset() override;

        // Joystick state methods
        uint8_t getState() const;
        void setState(uint8_t newState);
        bool isDirectionPressed(direction dir) const;
        bool isButtonPressed() const;

        // Port method
        int getPort() const;

    protected:

    private:
        int port;
        uint8_t state;
};

#endif // JOYSTICK_H
