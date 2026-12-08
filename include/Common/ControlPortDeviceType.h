// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef CONTROLPORTDEVICETYPE_H
#define CONTROLPORTDEVICETYPE_H

#include <cstdint>

enum class ControlPortDeviceType : uint8_t
{
    None      = 0x00,
    Joystick  = 0x01,
    Paddles   = 0x02,
    Mouse1351 = 0x03,
    LightPen  = 0x04
};

#endif // CONTROLPORTDEVICETYPE_H
