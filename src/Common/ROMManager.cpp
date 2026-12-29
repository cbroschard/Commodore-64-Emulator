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

const std::vector<KnownROM>& ROMManager::getKnownROMs()
{
    static const std::vector<KnownROM> knownROMs =
    {
        // Commodore 64 BASIC
        {
            ROMType::BASIC,
            "Commodore BASIC V2 (901226-01)",
            "89878cea0a268734696de11c4bae593eaaa506465d2029d619c0e0cbccdfa62d"
        },

        // Commodore 64 KERNAL
        {
            ROMType::KERNAL,
            "Commodore KERNAL Revision 3 (901227-03)",
            "83c60d47047d7beab8e5b7bf6f67f80daa088b7a6a27de0d7e016f6484042721"
        },

        // Commodore 64 Character ROM
        {
            ROMType::Character,
            "Commodore Character ROM (901225-01)",
            "fd0d53b8480e86163ac98998976c72cc58d5dd8eb824ed7b829774e74213b420"
        },

        // Commodore 1541
        {
            ROMType::D1541Lo,
            "Commodore 1541 LO (325302-01)",
            "6fa7b07aff92da66b0a28a52bb3c82ffe310ab0fad2cc473b40137a8d299c7e5"
        },
        {
            ROMType::D1541Hi,
            "Commodore 1541 HI (901229-01)",
            "1b216f85c6fdd91b91bfd256affd9661d79fa411441a57d728d113ecf5b5451b"
        },

        // Commodore 1571
        {
            ROMType::D1571,
            "Commodore 1571 (310654-03)",
            "efdff580d42d707abff236a5d6d1187d0fa6860970e9cd674b82806991ed03b1"
        },
        {
            ROMType::D1571,
            "Commodore 1571 (310654-05)",
            "1fd73459b54a72a737609a879c283645acc37835de2c121633153db9fac81d45"
        },

        // Commodore 1581
        {
            ROMType::D1581,
            "Commodore 1581 (318045-02)",
            "8f689277f36be357f5f105e6e606c35c42e73c581cdeec14b58f31850dfbcfcb"
        },

        // Commodore 2031
        {
            ROMType::D2031Lo,
            "Commodore 2031 DOS 2.6 LO (901484-03)",
            "9aab3643b030afae240f91d05a35ef43f8b98c560b637a1450846a71d4970748"
        },
        {
            ROMType::D2031Hi,
            "Commodore 2031 DOS 2.6 HI (901484-05)",
            "e13cf06c6fe7cd45622a52da7fd36123787f64b2e00d311a38d19c9fc3a53f93"
        },

        // Commodore 4040
        {
            ROMType::D4040FDC,
            "Commodore 4040 DOS 2 FDC (901466-04)",
            "9403129c2f33652b9e444e15d95f20efa762eb9871c93f208d584c7484eaaccf"
        },
        {
            ROMType::D4040Lo,
            "Commodore 4040 DOS 2 Rev 2 LO (901468-14)",
            "dc895641ad7ee9747eeda7f7617ef99e12e3793f3903345ec9da713c54a82648"
        },
        {
            ROMType::D4040Hi1,
            "Commodore 4040 DOS 2 Rev 2 HI 1 (901468-15)",
            "87f89f9fc41c3d073281ceb8f4002f70a7d17e1e7dac93e35d28be3adf8ad04a"
        },
        {
            ROMType::D4040Hi2,
            "Commodore 4040 DOS 2 Rev 2 HI 2 (901468-16)",
            "acabbfc1b0d596e84cd0de9418864ac59e2e1e53393e6a31ae783fcbf80fd7a3"
        }
    };

    return knownROMs;
}

const KnownROM* ROMManager::identifyROM(const std::string& checksum)
{
    if (checksum.empty())
        return nullptr;

    for (const auto& rom : getKnownROMs())
    {
        if (checksum == rom.sha256)
            return &rom;
    }

    return nullptr;
}

bool ROMManager::validateROMForType(ROMType type, const fs::path& path, std::string& error)
{
    error.clear();

    const auto& definition = getROMDefinition(type);

    if (!validateROMFile(path, definition.acceptedSizes))
    {
        error = std::string("Invalid ") +
            definition.name + " ROM.\n\n"
            "Accepted sizes: ";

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

    const std::string checksum = SHA256::calculateFile(path);

    if (checksum.empty())
    {
        error = "Unable to calculate ROM checksum.";
        return false;
    }

    const KnownROM* known = identifyROM(checksum);

    // Reject recognized firmware assigned to the wrong ROM type.
    if (known && known->type != type)
    {
        error =
            std::string("The selected file was identified as:\n\n") +
            known->revision +
            "\n\nIt cannot be installed as the " +
            definition.name + " ROM.";

        return false;
    }

    // Unknown firmware remains supported.
    return true;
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

    if (!validateROMForType(type, source, error))
        return false;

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
    if (!validateROMForType(type, tempPath, error))
    {
        cleanup();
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

    const auto normalize = [](std::string name)
    {
        std::transform(
            name.begin(),
            name.end(),
            name.begin(),
            [](unsigned char c) -> char
            {
                if (c >= 'A' && c <= 'Z')
                    return static_cast<char>(c - 'A' + 'a');

                return static_cast<char>(c);
            });

        return name;
    };

    const auto addMatch = [&](ROMType type, const fs::path& path)
    {
        if (matches.contains(type))
            ambiguous.insert(type);
        else
            matches.emplace(type, path);
    };

    for (const auto& entry : fs::directory_iterator(directory))
    {
        std::error_code ec;

        const auto status = entry.symlink_status(ec);

        if (ec || !fs::is_regular_file(status))
            continue;

        const auto& path = entry.path();

        const auto fileSize = entry.file_size(ec);

        if (ec)
            continue;

        // Avoid hashing files that cannot be ROM images.
        bool validSize = false;

        for (const auto& definition : getROMDefinitions())
        {
            for (const auto size : definition.acceptedSizes)
            {
                if (fileSize == size)
                {
                    validSize = true;
                    break;
                }
            }

            if (validSize)
                break;
        }

        if (!validSize)
            continue;

        // First attempt checksum-based identification.
        const std::string checksum = SHA256::calculateFile(path);

        if (checksum.empty())
            continue;

        const KnownROM* known = identifyROM(checksum);

        if (known)
        {
            const auto& definition = getROMDefinition(known->type);

            if (validateROMFile(path, definition.acceptedSizes))
                addMatch(known->type, path);

            continue;
        }

        // Fall back to filename-based identification.
        const std::string filename = normalize(path.filename().string());

        for (const auto& definition : getROMDefinitions())
        {
            const fs::path expectedPath(definition.filename);
            const std::string expectedName = normalize(expectedPath.filename().string());
            const std::string expectedStem = normalize(expectedPath.stem().string());

            const bool nameMatches =
                filename == expectedName ||
                filename == expectedStem ||
                filename == expectedStem + ".rom" ||
                filename == expectedStem + ".bin";

            if (!nameMatches)
                continue;

            if (!validateROMFile(path, definition.acceptedSizes))
                continue;

            addMatch(definition.type, path);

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
