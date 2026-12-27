// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "ControlPort/LightPen.h"
#include "StateReader.h"
#include "StateWriter.h"

LightPen::LightPen(int portNumber) :
    port(portNumber),
    state(0xFF),
    targetX(0),
    targetY(0),
    pressed(false)
{
    if (portNumber != 1)
        throw std::invalid_argument("Light Pen must be attached to Control Port 1!");
}

LightPen::~LightPen() = default;

void LightPen::saveState(StateWriter& wrtr) const
{
    wrtr.writeBool(pressed);
    wrtr.writeU8(state);

    wrtr.writeU16(targetX);
    wrtr.writeU16(targetY);
}

bool LightPen::loadState(StateReader& rdr)
{
    if (!rdr.readBool(pressed))
        return false;

    if (!rdr.readU8(state))
        return false;

    if (!rdr.readU16(targetX))
        return false;

    if (!rdr.readU16(targetY))
        return false;

    return true;
}

void LightPen::reset()
{
    state       = 0xFF;

    targetX     = 0;
    targetY     = 0;

    pressed     = false;
}

uint8_t LightPen::readDigital() const
{
    return static_cast<uint8_t>(state | 0xEF);
}

void LightPen::setPressed(bool newPressed)
{
    pressed = newPressed;

    if (!pressed)
        state |= 0x10;
}

void LightPen::updateRaster(uint16_t x, uint16_t y)
{
    // Return the light pen signal to its inactive state.
    state |= 0x10;

    if (!pressed)
        return;

    // Sample the light pen using a two-dot window.
    if (y == targetY && targetX >= x && targetX < x + 2)
        state &= ~0x10;
}

void LightPen::setPosition(uint16_t x, uint16_t y)
{
    targetX = x;
    targetY = y;
}
