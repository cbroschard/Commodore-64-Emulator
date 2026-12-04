// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Input/Keyboard.h"
#include "CIA1.h"
#include "NMILine.h"

Keyboard::Keyboard() :
    nmiLine(nullptr),
    keyProcessed(false),
    shiftPressed(false)
{
    initKeyboard();
}

Keyboard::~Keyboard() = default;

void Keyboard::rebuildKeyMatrix()
{
    // Release all physical matrix positions.
    for (size_t i = 0; i < 8; ++i)
        keyMatrix[i] = 0xFF;

    auto isPressed = [this](SDL_Scancode key) -> bool
    {
        return pressedHostKeys[static_cast<size_t>(key)];
    };

    auto pressMatrixKey = [this](uint8_t row, uint8_t col)
    {
        keyMatrix[row] &= static_cast<uint8_t>(~(1u << col));
    };

    // Apply directly mapped host keys.
    for (const auto& [scancode, position] : keyMap)
    {
        if (isPressed(scancode))
        {
            const auto& [row, col] = position;
            pressMatrixKey(row, col);
        }
    }

    // Horizontal cursor keys.
    if (isPressed(SDL_SCANCODE_RIGHT) || isPressed(SDL_SCANCODE_LEFT))
        pressMatrixKey(0, 2);

    // Vertical cursor keys.
    if (isPressed(SDL_SCANCODE_DOWN) || isPressed(SDL_SCANCODE_UP))
        pressMatrixKey(0, 7);

    // Even-numbered function keys share the
    // preceding odd-numbered physical C64 key.
    if (isPressed(SDL_SCANCODE_F2))
        pressMatrixKey(0, 4);

    if (isPressed(SDL_SCANCODE_F4))
        pressMatrixKey(0, 5);

    if (isPressed(SDL_SCANCODE_F6))
        pressMatrixKey(0, 6);

    if (isPressed(SDL_SCANCODE_F8))
        pressMatrixKey(0, 3);

    // Determine whether a host key requires
    // synthetic C64 left Shift.
    const bool syntheticShift =
        isPressed(SDL_SCANCODE_LEFT) ||
        isPressed(SDL_SCANCODE_UP)   ||
        isPressed(SDL_SCANCODE_F2)   ||
        isPressed(SDL_SCANCODE_F4)   ||
        isPressed(SDL_SCANCODE_F6)   ||
        isPressed(SDL_SCANCODE_F8);

    if (syntheticShift)
        pressMatrixKey(1, 7);

    // Reflect the effective emulated Shift state.
    shiftPressed = isPressed(SDL_SCANCODE_LSHIFT) || isPressed(SDL_SCANCODE_RSHIFT) || syntheticShift;
}

void Keyboard::initKeyboard()
{
    pressedHostKeys.fill(false);

    //Initialize the keyboard so that no keys are pressed
     for(size_t i=0 ; i < 8 ; i++)
    {
        keyMatrix[i] = 0xff;
    }

    // Make the ordered pairs according to the c64 keyboard matrix layout
    // Letters
    keyMap[SDL_SCANCODE_A] = std::make_pair(1,2);
    keyMap[SDL_SCANCODE_B] = std::make_pair(3,4);
    keyMap[SDL_SCANCODE_C] = std::make_pair(2,4);
    keyMap[SDL_SCANCODE_D] = std::make_pair(2,2);
    keyMap[SDL_SCANCODE_E] = std::make_pair(1,6);
    keyMap[SDL_SCANCODE_F] = std::make_pair(2,5);
    keyMap[SDL_SCANCODE_G] = std::make_pair(3,2);
    keyMap[SDL_SCANCODE_H] = std::make_pair(3,5);
    keyMap[SDL_SCANCODE_I] = std::make_pair(4,1);
    keyMap[SDL_SCANCODE_J] = std::make_pair(4,2);
    keyMap[SDL_SCANCODE_K] = std::make_pair(4,5);
    keyMap[SDL_SCANCODE_L] = std::make_pair(5,2);
    keyMap[SDL_SCANCODE_M] = std::make_pair(4,4);
    keyMap[SDL_SCANCODE_N] = std::make_pair(4,7);
    keyMap[SDL_SCANCODE_O] = std::make_pair(4,6);
    keyMap[SDL_SCANCODE_P] = std::make_pair(5,1);
    keyMap[SDL_SCANCODE_Q] = std::make_pair(7,6);
    keyMap[SDL_SCANCODE_R] = std::make_pair(2,1);
    keyMap[SDL_SCANCODE_S] = std::make_pair(1,5);
    keyMap[SDL_SCANCODE_T] = std::make_pair(2,6);
    keyMap[SDL_SCANCODE_U] = std::make_pair(3,6);
    keyMap[SDL_SCANCODE_V] = std::make_pair(3,7);
    keyMap[SDL_SCANCODE_W] = std::make_pair(1,1);
    keyMap[SDL_SCANCODE_X] = std::make_pair(2,7);
    keyMap[SDL_SCANCODE_Y] = std::make_pair(3,1);
    keyMap[SDL_SCANCODE_Z] = std::make_pair(1,4);

    // NUMBER KEYS (0-9)
    keyMap[SDL_SCANCODE_0] = std::make_pair(4,3);
    keyMap[SDL_SCANCODE_1] = std::make_pair(7,0);
    keyMap[SDL_SCANCODE_2] = std::make_pair(7,3);
    keyMap[SDL_SCANCODE_3] = std::make_pair(1,0);
    keyMap[SDL_SCANCODE_4] = std::make_pair(1,3);
    keyMap[SDL_SCANCODE_5] = std::make_pair(2,0);
    keyMap[SDL_SCANCODE_6] = std::make_pair(2,3);
    keyMap[SDL_SCANCODE_7] = std::make_pair(3,0);
    keyMap[SDL_SCANCODE_8] = std::make_pair(3,3);
    keyMap[SDL_SCANCODE_9] = std::make_pair(4,0);

    // FUNCTION KEYS
    keyMap[SDL_SCANCODE_F1] = std::make_pair(0,4);
    keyMap[SDL_SCANCODE_F3] = std::make_pair(0,5);
    keyMap[SDL_SCANCODE_F5] = std::make_pair(0,6);
    keyMap[SDL_SCANCODE_F7] = std::make_pair(0,3);

    // CONTROL KEYS
    keyMap[SDL_SCANCODE_LSHIFT] = std::make_pair(1,7);  // LEFT SHIFT
    keyMap[SDL_SCANCODE_RSHIFT] = std::make_pair(6,4);  // RIGHT SHIFT
    keyMap[SDL_SCANCODE_GRAVE] = std::make_pair(7,1);   // LEFT ARROW
    keyMap[SDL_SCANCODE_LCTRL] = std::make_pair(7,5);    // CONTROL KEY

    // SPECIAL KEYS
    keyMap[SDL_SCANCODE_BACKSPACE] = std::make_pair(0,0);  // DELETE
    keyMap[SDL_SCANCODE_RETURN] = std::make_pair(0,1);     // RETURN
    keyMap[SDL_SCANCODE_SPACE] = std::make_pair(7,4);      // SPACE
    keyMap[SDL_SCANCODE_HOME] = std::make_pair(6,3);       // HOME KEY
    keyMap[SDL_SCANCODE_ESCAPE] = std::make_pair(7,7);     // RUN/STOP

    // PUNCTUATION & SYMBOLS
    keyMap[SDL_SCANCODE_EQUALS] = std::make_pair(6,5);      // =
    keyMap[SDL_SCANCODE_KP_PLUS] = std::make_pair(5,0);     // +
    keyMap[SDL_SCANCODE_KP_MULTIPLY] = std::make_pair(6,1); // *
    keyMap[SDL_SCANCODE_PERIOD] = std::make_pair(5,4);      // .
    keyMap[SDL_SCANCODE_MINUS] = std::make_pair(5,3);       // -
    keyMap[SDL_SCANCODE_SLASH] = std::make_pair(6,7);       // /
    keyMap[SDL_SCANCODE_COMMA] = std::make_pair(5,7);       // ,
    keyMap[SDL_SCANCODE_LEFTBRACKET] = std::make_pair(5,5); // :
    keyMap[SDL_SCANCODE_SEMICOLON] = std::make_pair(6,2);   // ;
    keyMap[SDL_SCANCODE_APOSTROPHE] = std::make_pair(5,6);  // "
    keyMap[SDL_SCANCODE_RCTRL] = std::make_pair(7,2);       // RIGHT CTRL
}

void Keyboard::processKey(SDL_Scancode scancode, bool isKeyDown)
{
    keyProcessed = false;

    const int index = static_cast<int>(scancode);

    if (index < 0 || index >= SDL_SCANCODE_COUNT)
        return;

    const bool directlyMapped = keyMap.find(scancode) != keyMap.end();

    const bool compositeKey =
        scancode == SDL_SCANCODE_LEFT  ||
        scancode == SDL_SCANCODE_RIGHT ||
        scancode == SDL_SCANCODE_UP    ||
        scancode == SDL_SCANCODE_DOWN  ||
        scancode == SDL_SCANCODE_F2    ||
        scancode == SDL_SCANCODE_F4    ||
        scancode == SDL_SCANCODE_F6    ||
        scancode == SDL_SCANCODE_F8;

    if (!directlyMapped && !compositeKey)
        return;

    keyProcessed = true;

    if (pressedHostKeys[index] == isKeyDown)
        return;

    pressedHostKeys[index] = isKeyDown;

    rebuildKeyMatrix();
}

void Keyboard::handleKeyDown(SDL_Scancode key)
{
    // RESTORE is connected to NMI rather than
    // the physical keyboard matrix.
    if (key == SDL_SCANCODE_PAGEUP)
    {
        if (!pressedHostKeys[SDL_SCANCODE_PAGEUP])
        {
            pressedHostKeys[SDL_SCANCODE_PAGEUP] = true;

            if (nmiLine)
                nmiLine->raiseNMI(NMILine::RESTORE);
        }

        return;
    }

    processKey(key, true);
}

void Keyboard::handleKeyUp(SDL_Scancode key)
{
    if (key == SDL_SCANCODE_PAGEUP)
    {
        pressedHostKeys[SDL_SCANCODE_PAGEUP] = false;

        if (nmiLine)
            nmiLine->clearNMI(NMILine::RESTORE);

        return;
    }

    processKey(key, false);
}

uint8_t Keyboard::readRow(uint8_t rowIndex) const
{
    return rowIndex < 8 ? keyMatrix[rowIndex] : 0xFF;
}

void Keyboard::resetKeyboard()
{
    pressedHostKeys.fill(false);

    rebuildKeyMatrix();

    keyProcessed = false;

    if (nmiLine)
        nmiLine->clearNMI(NMILine::RESTORE);
}
