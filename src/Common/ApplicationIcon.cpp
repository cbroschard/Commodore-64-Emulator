// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Common/ApplicationIcon.h"
#include "Common/ApplicationIconData.h"

bool ApplicationIcon::apply(SDL_Window* window)
{
    if (!window)
        return false;

    SDL_IOStream* stream = SDL_IOFromConstMem(
        ApplicationIconData,
        sizeof(ApplicationIconData));

    if (!stream)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
            "Unable to create application icon stream: %s",
            SDL_GetError());

        return false;
    }

    SDL_Surface* surface = SDL_LoadBMP_IO(stream, true);

    if (!surface)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
            "Unable to load application icon: %s",
            SDL_GetError());

        return false;
    }

    const bool success = SDL_SetWindowIcon(window, surface);

    if (!success)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
            "Unable to set application icon: %s",
            SDL_GetError());
    }

    SDL_DestroySurface(surface);

    return success;
}
