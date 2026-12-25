// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Common/ErrorReporter.h"
#include <SDL3/SDL.h>
#include <iostream>

void ErrorReporter::showError(const std::string& title, const std::string& message)
{
    std::cerr << "[ERROR] " << title << ": " << message << std::endl;

    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), message.c_str(), nullptr))
    {
        std::cerr << "[ErrorReporter] Unable to display dialog: "
                  << SDL_GetError() << std::endl;
    }
}

void ErrorReporter::showWarning(const std::string& title, const std::string& message)
{
    std::cerr << "[WARNING] " << title << ": " << message << std::endl;

    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title.c_str(), message.c_str(), nullptr))
    {
        std::cerr << "[ErrorReporter] Unable to display dialog: "
                  << SDL_GetError() << std::endl;
    }
}

void ErrorReporter::showFatalError(const std::string& message)
{
    showError("Commodore 64 Emulator - Fatal Error", message
    );
}
