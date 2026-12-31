// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef APPLICATIONICON_H_INCLUDED
#define APPLICATIONICON_H_INCLUDED

#include <SDL3/SDL.h>

class ApplicationIcon
{
    public:
        ApplicationIcon() = delete;

        static bool apply(SDL_Window* window);
};

#endif // APPLICATIONICON_H_INCLUDED
