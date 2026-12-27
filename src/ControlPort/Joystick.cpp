// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "ControlPort/Joystick.h"
#include "StateReader.h"
#include "StateWriter.h"

Joystick::Joystick(int portNumber) :
    port(portNumber),
    state(0xFF)
{
    if (portNumber != 1 && portNumber != 2)
    {
        throw std::invalid_argument("Port must be set to either 1 or 2!");
    }
}

Joystick::~Joystick() = default;

void Joystick::saveState(StateWriter& wrtr) const
{
    wrtr.writeU8(state);
}

bool Joystick::loadState(StateReader& rdr)
{
    uint8_t savedState = 0xFF;

    if (!rdr.readU8(savedState))
        return false;

    // Only bits 0-4 represent joystick signals.
    state = static_cast<uint8_t>((savedState & 0x1F) | 0xE0);

    return true;
}

uint8_t Joystick::getState() const
{
    return state;
}

void Joystick::setState(uint8_t newState)
{
    state = newState;
}

bool Joystick::isDirectionPressed(direction dir) const
{
    return (state & dir) == 0;
}

bool Joystick::isButtonPressed() const
{
    return (state & button) == 0;
}

int Joystick::getPort() const
{
    return port;
}

uint8_t Joystick::readDigital() const
{
    return static_cast<uint8_t>((state & 0x1F) | 0xE0);
}

void Joystick::reset()
{
    state = 0xFF;
}
