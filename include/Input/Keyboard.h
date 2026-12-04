// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <array>
#include <bitset>
#include <iostream>
#include <SDL3/sdl.h>
#include <unordered_map>
#include <vector>

class NMILine;

class Keyboard
{
    public:
        Keyboard();
        virtual ~Keyboard();

        inline void attachNMILineInstance(NMILine* nmiLine) { this->nmiLine = nmiLine; }

        // Define the 8x8 matrix to represent the keyboard (8 rows, 8 columns)
        uint8_t keyMatrix[8];

        // Map SDL keys to matrix positions (row, column)
        std::unordered_map<SDL_Scancode,std::pair<int,int>> keyMap;

        uint8_t readRow(uint8_t rowIndex) const;

        void resetKeyboard();
        void handleKeyDown(SDL_Scancode key);
        void handleKeyUp(SDL_Scancode key);

    private:
        // non-owning pointers
        NMILine* nmiLine;

        // Authoritative host keyboard state.
        std::array<bool, SDL_SCANCODE_COUNT> pressedHostKeys{};

        // Rebuild the C64 keyboard matrix from active host keys.
        void rebuildKeyMatrix();

        void initKeyboard();
        void processKey(SDL_Scancode scancode, bool isKeyDown); // Helper for Key up and Key down methods
        bool keyProcessed; // Track whether or not there's something to do in key up/key down
        bool shiftPressed; // Handle shift + key combinations
};

#endif // KEYBOARD_H
