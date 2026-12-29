// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <atomic>
#include <fstream>
#include <iostream>
#include <SDL3/SDL.h>
#include "Common/ErrorReporter.h"
#include "Common/ROMManager.h"

namespace fs = std::filesystem;

namespace
{
    struct ROMDialogResult
    {
        std::atomic<bool> completed{false};
        std::string selectedPath;
        std::string error;
    };

    void SDLCALL romDialogCallback(void* userdata, const char* const* filelist, int filter)
    {
        (void)filter;

        auto* result = static_cast<ROMDialogResult*>(userdata);

        try
        {
            if (!filelist)
                result->error = SDL_GetError();
            else if (filelist[0])
                result->selectedPath = filelist[0];
        }
        catch (...)
        {
            // Treat unsuccessful selection as cancelled.
        }

        result->completed.store(true, std::memory_order_release);
    }
}

bool ROMManager::validateROMFile(const fs::path& path, std::initializer_list<std::uintmax_t> acceptedSizes)
{
    if (path.empty())
        return false;

    std::error_code ec;

    if (!fs::is_regular_file(path, ec) || ec)
        return false;

    std::ifstream file(path, std::ios::binary | std::ios::ate);

    if (!file)
        return false;

    const auto fileSize = file.tellg();

    if (fileSize < 0)
        return false;

    for (const auto expectedSize : acceptedSizes)
    {
        if (static_cast<std::uintmax_t>(static_cast<std::streamoff>(fileSize)) == expectedSize)
            return true;
    }

    return false;
}

std::string ROMManager::findROM(const std::string& configuredPath, const fs::path& userROMDirectory, const std::string& filename,
    std::initializer_list<std::uintmax_t> acceptedSizes)
{
    // Preserve valid configured ROM paths.
    if (validateROMFile(configuredPath, acceptedSizes))
        return configuredPath;

    // Check the user's imported ROM directory.
    const fs::path importedPath = userROMDirectory / filename;

    if (validateROMFile(importedPath, acceptedSizes))
        return importedPath.string();

    return {};
}

std::string ROMManager::browseForROM()
{
    ROMDialogResult result;

    SDL_ShowOpenFileDialog(romDialogCallback, &result, nullptr, nullptr, 0, nullptr, false);

    while (!result.completed.load(std::memory_order_acquire))
    {
        SDL_PumpEvents();
        SDL_Delay(10);
    }

    if (!result.error.empty())
        ErrorReporter::showError("ROM File Selection", result.error);

    return result.selectedPath;
}

bool ROMManager::ensureROM(std::string& romPath, const fs::path& userROMDirectory, const std::string& romName,
    const std::string& destinationName, std::initializer_list<std::uintmax_t> acceptedSizes)
{
    // Search for an existing valid ROM.
    const std::string existingROM = findROM(romPath, userROMDirectory, destinationName, acceptedSizes);

    if (!existingROM.empty())
    {
        romPath = existingROM;
        return true;
    }

    const fs::path destination = userROMDirectory / destinationName;

    // Build a description of accepted ROM sizes.
    std::string sizeDescription;

    for (const auto size : acceptedSizes)
    {
        if (!sizeDescription.empty())
            sizeDescription += " or ";

        sizeDescription += std::to_string(size);
    }

    while (true)
    {
        const std::string message = romName + " ROM is required.\n\n"
           "Accepted file sizes: " +
            sizeDescription +
            " bytes.\n\n"
            "Select the appropriate ROM file in "
            "the following file browser.";

        if (!SDL_ShowSimpleMessageBox(
                SDL_MESSAGEBOX_INFORMATION,
                "Commodore 64 ROM Setup",
                message.c_str(),
                nullptr))
        {
            return false;
        }

        const std::string selected = browseForROM();

        if (selected.empty())
            return false;

        const fs::path source = fs::path(std::u8string(selected.begin(), selected.end()));

        if (!validateROMFile(source, acceptedSizes))
        {
            ErrorReporter::showError("Invalid ROM",
                "The selected " + romName +
                " ROM is invalid or has an incorrect file size.\n\n"
                "Accepted sizes: " +
                sizeDescription + " bytes.");

            continue;
        }

        std::error_code ec;

        fs::copy_file(source, destination, fs::copy_options::overwrite_existing, ec);

        if (ec)
        {
            ErrorReporter::showError("ROM Import Failed",
                "Unable to import " + romName +
                " ROM:\n\n" + ec.message());

            continue;
        }

        if (!validateROMFile(destination, acceptedSizes))
        {
            ErrorReporter::showError("ROM Import Failed", "The imported ROM could not be validated.");
            continue;
        }

        romPath = destination.string();

        std::cout
            << "[ROM Setup] Imported "
            << romName << " ROM: "
            << destination << '\n';

        return true;
    }
}
