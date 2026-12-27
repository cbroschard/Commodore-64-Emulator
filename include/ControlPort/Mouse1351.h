// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MOUSE1351_H
#define MOUSE1351_H

#include <cstdint>
#include <string>
#include "ControlPort/ControlPortDevice.h"

class Mouse1351 : public ControlPortDevice
{
    public:
        explicit Mouse1351(int portNumber);
        ~Mouse1351() override;

        // Device identification
        inline ControlPortDeviceType getDeviceType() const override { return ControlPortDeviceType::Mouse1351; }

        // Save state
        void saveState(StateWriter& wrtr) const override;
        bool loadState(StateReader& rdr) override;

        // Control port device interface
        uint8_t readDigital() const override;
        uint8_t readPotX() const override;
        uint8_t readPotY() const override;

        void reset() override;

        // Relative mouse movement
        void move(int deltaX, int deltaY);

        // Mouse buttons
        void setLeftButton(bool pressed);
        void setRightButton(bool pressed);

        bool getLeftButton() const;
        bool getRightButton() const;

        // Internal position counters
        uint8_t getX() const;
        uint8_t getY() const;

        // Physical control port
        int getPort() const;

        // ML Monitor
        std::string dumpState() const;

    private:
        static constexpr uint8_t POSITION_MASK = 0x3F;

        static constexpr uint8_t LEFT_BUTTON_MASK  = 0x10;
        static constexpr uint8_t RIGHT_BUTTON_MASK = 0x01;

        static uint8_t encodePosition(uint8_t position);

        int port;

        // 6-bit wrapping position counters
        uint8_t x;
        uint8_t y;

        bool leftButton;
        bool rightButton;
};

#endif // MOUSE1351_H
