// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <stdexcept>
#include "ControlPort/Paddles.h"
#include "StateReader.h"
#include "StateWriter.h"

Paddles::Paddles(int portNumber) :
    port(portNumber),
    x(0x80),
    y(0x80),
    buttonX(false),
    buttonY(false)
{
    if (portNumber != 1 && portNumber != 2)
    {
        throw std::invalid_argument("Paddle port must be either 1 or 2!");
    }
}

Paddles::~Paddles() = default;

void Paddles::saveState(StateWriter& wrtr) const
{
    wrtr.writeU8(x);
    wrtr.writeU8(y);

    wrtr.writeBool(buttonX);
    wrtr.writeBool(buttonY);
}

bool Paddles::loadState(StateReader& rdr)
{
    uint8_t savedX = 0;
    uint8_t savedY = 0;

    uint8_t savedButtonX = 0;
    uint8_t savedButtonY = 0;

    if (!rdr.readU8(savedX))
        return false;

    if (!rdr.readU8(savedY))
        return false;

    if (!rdr.readU8(savedButtonX))
        return false;

    if (!rdr.readU8(savedButtonY))
        return false;

    // Validate serialized Boolean values.
    if (savedButtonX > 1 || savedButtonY > 1)
        return false;

    // Apply only after the entire payload is validated.
    x = savedX;
    y = savedY;

    buttonX = savedButtonX != 0;
    buttonY = savedButtonY != 0;

    return true;
}

void Paddles::reset()
{
    x = 0x80;
    y = 0x80;

    buttonX = false;
    buttonY = false;
}

uint8_t Paddles::readDigital() const
{
    uint8_t state = 0xFF;

    // Paddle X button (bit 2, active-low)
    if (buttonX)
        state &= static_cast<uint8_t>(~0x04);

    // Paddle Y button (bit 3, active-low)
    if (buttonY)
        state &= static_cast<uint8_t>(~0x08);

    return state;
}

uint8_t Paddles::readPotX() const
{
    return x;
}

uint8_t Paddles::readPotY() const
{
    return y;
}

void Paddles::setX(uint8_t value)
{
    x = value;
}

void Paddles::setY(uint8_t value)
{
    y = value;
}

uint8_t Paddles::getX() const
{
    return x;
}

uint8_t Paddles::getY() const
{
    return y;
}

void Paddles::setButtonX(bool pressed)
{
    buttonX = pressed;
}

void Paddles::setButtonY(bool pressed)
{
    buttonY = pressed;
}

bool Paddles::getButtonX() const
{
    return buttonX;
}

bool Paddles::getButtonY() const
{
    return buttonY;
}

int Paddles::getPort() const
{
    return port;
}
