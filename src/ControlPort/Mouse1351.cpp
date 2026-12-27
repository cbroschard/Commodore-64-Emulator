// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include "ControlPort/Mouse1351.h"
#include "StateReader.h"
#include "StateWriter.h"

Mouse1351::Mouse1351(int portNumber) :
    port(portNumber),
    x(0),
    y(0),
    leftButton(false),
    rightButton(false)
{
    if (portNumber != 1 && portNumber != 2)
    {
        throw std::invalid_argument("Mouse port must be either 1 or 2!");
    }
}

Mouse1351::~Mouse1351() = default;

void Mouse1351::saveState(StateWriter& wrtr) const
{
    wrtr.writeU8(x);
    wrtr.writeU8(y);

    wrtr.writeBool(leftButton);
    wrtr.writeBool(rightButton);
}

bool Mouse1351::loadState(StateReader& rdr)
{
    uint8_t savedX = 0;
    uint8_t savedY = 0;

    uint8_t savedLeftButton = 0;
    uint8_t savedRightButton = 0;

    if (!rdr.readU8(savedX))
        return false;

    if (!rdr.readU8(savedY))
        return false;

    if (!rdr.readU8(savedLeftButton))
        return false;

    if (!rdr.readU8(savedRightButton))
        return false;

    // Validate 6-bit position counters.
    if (savedX > POSITION_MASK || savedY > POSITION_MASK)
        return false;

    // Validate serialized Boolean values.
    if (savedLeftButton > 1 || savedRightButton > 1)
        return false;

    // Restore validated hardware state.
    x = savedX;
    y = savedY;

    leftButton = savedLeftButton != 0;
    rightButton = savedRightButton != 0;

    return true;
}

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

std::string Mouse1351::dumpState() const
{
    std::ostringstream oss;

    auto hexByte = [](uint8_t value) -> std::string
    {
        std::ostringstream hex;

        hex << "$"
            << std::hex
            << std::uppercase
            << std::setw(2)
            << std::setfill('0')
            << static_cast<int>(value);

        return hex.str();
    };

    oss << "  Device:          Commodore 1351\n";
    oss << "  Mode:            Proportional\n";
    oss << "  Attached:        Yes\n";

    // Internal position counters
    oss << "  Position X:      "
        << static_cast<int>(x)
        << " (" << hexByte(x) << ")\n";

    oss << "  Position Y:      "
        << static_cast<int>(y)
        << " (" << hexByte(y) << ")\n";

    // Analog outputs
    oss << "  POTX Output:     "
        << hexByte(readPotX()) << "\n";

    oss << "  POTY Output:     "
        << hexByte(readPotY()) << "\n";

    // Digital output
    oss << "  Digital Output:  "
        << hexByte(readDigital()) << "\n";

    // Mouse button states
    oss << "  Left Button:     "
        << (leftButton ? "Pressed" : "Released")
        << "\n";

    oss << "  Right Button:    "
        << (rightButton ? "Pressed" : "Released")
        << "\n";

    // Decode physical control port signals
    oss << "  Fire Line:       "
        << (leftButton ? "LOW" : "HIGH")
        << "\n";

    oss << "  Up Line:         "
        << (rightButton ? "LOW" : "HIGH")
        << "\n";

    return oss.str();
}
