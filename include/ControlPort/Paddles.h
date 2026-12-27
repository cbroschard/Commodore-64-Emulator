// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PADDLES_H
#define PADDLES_H

#include <cstdint>
#include "ControlPort/ControlPortDevice.h"

class Paddles : public ControlPortDevice
{
    public:
        explicit Paddles(int portNumber);
        ~Paddles() override;

        enum class Action
        {
            DecreaseX,
            IncreaseX,
            DecreaseY,
            IncreaseY,
            ButtonX,
            ButtonY
        };

        // Device identification
        inline ControlPortDeviceType getDeviceType() const override { return ControlPortDeviceType::Paddles; }

        // Save state
        void saveState(StateWriter& wrtr) const override;
        bool loadState(StateReader& rdr) override;

        // Control port device interface
        uint8_t readDigital() const override;
        uint8_t readPotX() const override;
        uint8_t readPotY() const override;
        void reset() override;

        // Paddle position methods
        void setX(uint8_t value);
        void setY(uint8_t value);

        uint8_t getX() const;
        uint8_t getY() const;

        // Paddle button methods
        void setButtonX(bool pressed);
        void setButtonY(bool pressed);

        bool getButtonX() const;
        bool getButtonY() const;

        // Physical control port
        int getPort() const;

    private:
        int port;

        uint8_t x;
        uint8_t y;

        bool buttonX;
        bool buttonY;
};

#endif // PADDLES_H
