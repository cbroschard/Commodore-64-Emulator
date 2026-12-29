// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <map>
#include <SDL3/SDL.h>
#include <set>
#include <stdexcept>
#include "Common/ErrorReporter.h"
#include "Common/ROMManager.h"
#include "Common/SHA256.h"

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

const std::vector<ROMDefinition>& ROMManager::getROMDefinitions()
{
    // Static size lists remain valid throughout the application lifetime.
    static const std::initializer_list<std::uintmax_t> size1K = {1024};
    static const std::initializer_list<std::uintmax_t> size4K = {4096};
    static const std::initializer_list<std::uintmax_t> size8K = {8192};
    static const std::initializer_list<std::uintmax_t> size16K32K = {16384, 32768};

    static const std::vector<ROMDefinition> definitions =
    {
        // Required C64 system ROMs
        {ROMType::BASIC, "BASIC", "Commodore 64",
            "c64.BASIC.ROM", "basic", size8K, true},

        {ROMType::KERNAL, "KERNAL", "Commodore 64",
            "c64.Kernal.ROM", "kernal", size8K, true},

        {ROMType::Character, "Character", "Commodore 64",
            "c64.CHAR.ROM", "chargen", size4K, true},

        // Commodore 1541
        {ROMType::D1541Lo, "1541 LO", "Commodore 1541",
            "1541.LO.ROM", "1541-lo.rom", size8K, false},

        {ROMType::D1541Hi, "1541 HI", "Commodore 1541",
            "1541.HI.ROM", "1541-hi.rom", size8K, false},

        // Commodore 1571
        {ROMType::D1571, "1571", "Commodore 1571",
            "1571.ROM", "1571.rom", size16K32K, false},

        // Commodore 1581
        {ROMType::D1581, "1581", "Commodore 1581",
            "1581.ROM", "1581.rom", size16K32K, false},

        // Commodore 2031
        {ROMType::D2031Lo, "2031 LO", "Commodore 2031",
            "2031.LO.ROM", "2031-lo.rom", size8K, false},

        {ROMType::D2031Hi, "2031 HI", "Commodore 2031",
            "2031.HI.ROM", "2031-hi.rom", size8K, false},

        // Commodore 4040
        {ROMType::D4040FDC, "4040 FDC", "Commodore 4040",
            "4040.FDC.ROM", "4040-fdc.rom", size1K, false},

        {ROMType::D4040Lo, "4040 LO", "Commodore 4040",
            "4040.LO.ROM", "4040-lo.rom", size4K, false},

        {ROMType::D4040Hi1, "4040 HI 1", "Commodore 4040",
            "4040.HI.ROM1", "4040-hi1.rom", size4K, false},

        {ROMType::D4040Hi2, "4040 HI 2", "Commodore 4040",
            "4040.HI.ROM2", "4040-hi2.rom", size4K, false},

        // MPS-803 Printer
        {ROMType::MPS803, "MPS-803 Character", "MPS-803 Printer",
            "MPS803.ROM", "mps803.rom", size4K, false}
    };

    return definitions;
}

const ROMDefinition& ROMManager::getROMDefinition(ROMType type)
{
    for (const auto& definition : getROMDefinitions())
    {
        if (definition.type == type)
            return definition;
    }

    throw std::invalid_argument("Unknown ROM type.");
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
    // Prefer firmware explicitly installed by the user.
    const fs::path importedPath = userROMDirectory / filename;

    if (!userROMDirectory.empty() && validateROMFile(importedPath, acceptedSizes))
        return importedPath.string();

    // Fall back to the original configured ROM.
    if (validateROMFile(configuredPath, acceptedSizes))
        return configuredPath;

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

bool ROMManager::importROM(ROMType type, const fs::path& source, const fs::path& userROMDirectory, std::string& installedPath,
    std::string& error, bool replaceExisting)
{
    installedPath.clear();
    error.clear();

    const auto& definition = getROMDefinition(type);

    if (userROMDirectory.empty())
    {
        error = "The user ROM directory has not been configured.";
        return false;
    }

    if (!validateROMFile(source, definition.acceptedSizes))
    {
        error = std::string("Invalid ") + definition.name + " ROM.\n\nAccepted sizes: ";

        bool first = true;

        for (const auto size : definition.acceptedSizes)
        {
            if (!first)
                error += " or ";

            error += std::to_string(size);
            first = false;
        }

        error += " bytes.";
        return false;
    }

    std::error_code ec;

    fs::create_directories(userROMDirectory, ec);

    if (ec)
    {
        error = "Unable to create ROM directory: " +
            ec.message();

        return false;
    }

    const fs::path destination = userROMDirectory / definition.filename;

    // Preserve valid firmware unless replacement was requested.
    if (!replaceExisting && validateROMFile(destination, definition.acceptedSizes))
    {
        installedPath = destination.string();
        return true;
    }

    // Stage the replacement before modifying the existing ROM.
    fs::path tempDirectory = destination;
    tempDirectory += ".installing";

    const fs::path tempPath = tempDirectory / "rom.tmp";
    const std::string destinationString = destination.string();

    if (!fs::create_directory(tempDirectory, ec))
    {
        error = "Unable to reserve temporary ROM directory.";

        if (ec)
            error += "\n\n" + ec.message();

        return false;
    }

    const auto cleanup = [&]()
    {
        std::error_code cleanupError;
        fs::remove(tempPath, cleanupError);
        cleanupError.clear();
        fs::remove(tempDirectory, cleanupError);
    };

    // Copy into temporary storage.
    if (!fs::copy_file(source, tempPath, ec))
    {
        cleanup();
        error = "Unable to copy ROM: " + ec.message();
        return false;
    }

    // Validate the staged firmware.
    if (!validateROMFile(tempPath, definition.acceptedSizes))
    {
        cleanup();
        error = "The imported ROM could not be validated.";
        return false;
    }

    // Replace the destination only after successful validation.
    fs::rename(tempPath, destination, ec);

    if (ec)
    {
        cleanup();
        error = "Unable to install ROM: " + ec.message();
        return false;
    }

    cleanup();
    installedPath = destinationString;

    const std::string checksum = SHA256::calculateFile(destination);

    std::cout
        << "[ROM Manager] Installed "
        << definition.name << " ROM: "
        << destination << '\n';

    if (!checksum.empty())
    {
        std::cout
            << "[ROM Manager] SHA-256: "
            << checksum << '\n';
    }

    return true;
}

std::string ROMManager::findROM(ROMType type, const std::string& configuredPath, const fs::path& userROMDirectory)
{
    const auto& definition = getROMDefinition(type);
    return findROM(configuredPath, userROMDirectory, definition.filename, definition.acceptedSizes);
}

bool ROMManager::ensureROM(ROMType type, std::string& romPath,  const fs::path& userROMDirectory)
{
    const auto& definition = getROMDefinition(type);
    return ensureROM(romPath, userROMDirectory, definition.name, definition.filename, definition.acceptedSizes);
}

bool ROMManager::canRemoveROM(ROMType type, const fs::path& userROMDirectory)
{
    const auto& definition = getROMDefinition(type);

    // Required system ROMs cannot be removed.
    if (definition.required || userROMDirectory.empty())
        return false;

    const fs::path destination = userROMDirectory / definition.filename;

    std::error_code ec;

    const auto status = fs::symlink_status(destination, ec);

    if (ec)
        return false;

    // Only allow regular files, not directories or symlinks.
    return fs::is_regular_file(status);
}

bool ROMManager::removeROM(ROMType type, const fs::path& userROMDirectory, std::string& error)
{
    error.clear();

    const auto& definition = getROMDefinition(type);

    if (definition.required)
    {
        error = "Required system ROMs cannot be removed.";
        return false;
    }

    if (!canRemoveROM(type, userROMDirectory))
    {
        error = "The ROM is not a removable file in "
                "the managed ROM directory.";

        return false;
    }

    const fs::path destination = userROMDirectory / definition.filename;

    std::error_code ec;

    if (!fs::remove(destination, ec))
    {
        error = "Unable to remove ROM.";

        if (ec)
            error += "\n\n" + ec.message();

        return false;
    }

    std::cout
        << "[ROM Manager] Removed "
        << definition.name << " ROM: "
        << destination << '\n';

    return true;
}

std::vector<ROMCandidate> ROMManager::scanROMDirectory(const fs::path& directory)
{
    std::vector<ROMCandidate> candidates;

    std::map<ROMType, fs::path> matches;
    std::set<ROMType> ambiguous;

    // Normalize ASCII filenames for case-insensitive matching.
    const auto normalize = [](std::string name)
    {
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) -> char
            {
                if (c >= 'A' && c <= 'Z')
                    return static_cast<char>(c - 'A' + 'a');

                return static_cast<char>(c);
            });

        return name;
    };

    for (const auto& entry : fs::directory_iterator(directory))
    {
        std::error_code ec;

        const auto status = entry.symlink_status(ec);

        if (ec || !fs::is_regular_file(status))
            continue;

        const auto& path = entry.path();

        const std::string filename = normalize(path.filename().string());

        for (const auto& definition : getROMDefinitions())
        {
            const fs::path expectedPath(definition.filename);

            const std::string expectedName = normalize(expectedPath.filename().string());
            const std::string expectedStem = normalize(expectedPath.stem().string());

            // Recognize standardized filenames and common extensions.
            const bool nameMatches =
                filename == expectedName ||
                filename == expectedStem ||
                filename == expectedStem + ".rom" ||
                filename == expectedStem + ".bin";

            if (!nameMatches)
                continue;

            if (!validateROMFile(path, definition.acceptedSizes))
                continue;

            // Do not guess when multiple candidates match a ROM.
            if (matches.contains(definition.type))
                ambiguous.insert(definition.type);
            else
                matches.emplace(definition.type, path);

            break;
        }
    }

    for (const auto& definition : getROMDefinitions())
    {
        if (ambiguous.contains(definition.type))
            continue;

        const auto it = matches.find(definition.type);

        if (it != matches.end())
            candidates.push_back({definition.type, it->second});
    }

    return candidates;
}
