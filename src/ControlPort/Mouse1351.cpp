// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <stdexcept>
#include "ControlPort/Mouse1351.h"

Mouse1351::Mouse1351(int port) :
    port(port),
    x(0),
    y(0),
    leftButton(false),
    rightButton(false)
{
    if (port != 1 && port != 2)
    {
        throw std::invalid_argument("Mouse port must be either 1 or 2!");
    }
}

Mouse1351::~Mouse1351() = default;

void Mouse1351::reset()
{
    x = 0;
    y = 0;

    leftButton = false;
    rightButton = false;
}

void Mouse1351::move(int deltaX, int deltaY)
{
    // Horizontal position wraps modulo 64.
    x = static_cast<uint8_t>((static_cast<uint32_t>(x) + static_cast<uint32_t>(deltaX)) & POSITION_MASK);

    // Invert host Y movement for C64 mouse coordinates.
    y = static_cast<uint8_t>((static_cast<uint32_t>(y) - static_cast<uint32_t>(deltaY)) & POSITION_MASK);
}

uint8_t Mouse1351::readDigital() const
{
    uint8_t state = 0xFF;

    // Left mouse button uses the joystick fire line.
    if (leftButton)
        state &= static_cast<uint8_t>(~LEFT_BUTTON_MASK);

    // Right mouse button uses the joystick up line.
    if (rightButton)
        state &= static_cast<uint8_t>(~RIGHT_BUTTON_MASK);

    return state;
}

uint8_t Mouse1351::readPotX() const
{
    return encodePosition(x);
}

uint8_t Mouse1351::readPotY() const
{
    return encodePosition(y);
}

uint8_t Mouse1351::encodePosition(uint8_t position)
{
    // Position is encoded in bits 1-6.
    return static_cast<uint8_t>((position & POSITION_MASK) << 1);
}

void Mouse1351::setLeftButton(bool pressed)
{
    leftButton = pressed;
}

void Mouse1351::setRightButton(bool pressed)
{
    rightButton = pressed;
}

bool Mouse1351::getLeftButton() const
{
    return leftButton;
}

bool Mouse1351::getRightButton() const
{
    return rightButton;
}

uint8_t Mouse1351::getX() const
{
    return x;
}

uint8_t Mouse1351::getY() const
{
    return y;
}

int Mouse1351::getPort() const
{
    return port;
}
