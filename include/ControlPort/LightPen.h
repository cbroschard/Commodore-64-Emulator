// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef LIGHTPEN_H
#define LIGHTPEN_H

#include <cstdint>
#include <stdexcept>
#include "ControlPort/ControlPortDevice.h"

class LightPen : public ControlPortDevice
{
    public:
        LightPen(int portNumber);
        virtual ~LightPen();

        // Device identification
        inline ControlPortDeviceType getDeviceType() const override { return ControlPortDeviceType::LightPen; }

        // Save state
        void saveState(StateWriter& wrtr) const override;
        bool loadState(StateReader& rdr) override;

        // Control port device interface
        uint8_t readDigital() const override;
        void reset() override;

        // Device state
        void setPressed(bool newPressed);

        void updateRaster(uint16_t x, uint16_t y);
        void setPosition(uint16_t x, uint16_t y);

        // ML Monitor
        inline int getPort() const { return port; }
        inline bool isPressed() const { return pressed; }
        inline uint16_t getTargetX() const { return targetX; }
        inline uint16_t getTargetY() const { return targetY; }
        inline bool isSignalHigh() const { return (state & 0x10) != 0; }

    private:
        int port;
        uint8_t state;

        uint16_t targetX;
        uint16_t targetY;

        bool pressed;
};

#endif // LIGHTPEN_H
