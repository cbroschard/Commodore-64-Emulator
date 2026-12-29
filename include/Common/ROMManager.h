// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef ROMMANAGER_H
#define ROMMANAGER_H

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

enum class ROMType
{
    BASIC,
    KERNAL,
    Character,

    D1541Lo,
    D1541Hi,

    D1571,
    D1581,

    D2031Lo,
    D2031Hi,

    D4040FDC,
    D4040Lo,
    D4040Hi1,
    D4040Hi2,

    MPS803
};

struct ROMDefinition
{
    ROMType type;

    const char* name;
    const char* category;
    const char* configKey;
    const char* filename;

    std::initializer_list<std::uintmax_t> acceptedSizes;

    bool required;
};

struct KnownROM
{
    ROMType type;
    const char* revision;
    const char* sha256;
};

struct ROMCandidate
{
    ROMType type;
    std::filesystem::path source;
};

class ROMManager
{
    public:
        ROMManager() = delete;

        static const std::vector<ROMDefinition>& getROMDefinitions();
        static const ROMDefinition& getROMDefinition(ROMType type);

        static const std::vector<KnownROM>& getKnownROMs();
        static const KnownROM* identifyROM(const std::string& checksum);
        static bool validateROMForType(ROMType type, const std::filesystem::path& path, std::string& error);

        static std::string findROM(ROMType type, const std::string& configuredPath, const std::filesystem::path& userROMDirectory);
        static bool ensureROM(ROMType type, std::string& romPath, const std::filesystem::path& userROMDirectory);
        static bool validateROMFile(const std::filesystem::path& path, std::initializer_list<std::uintmax_t> acceptedSizes);

        static std::string findROM(const std::string& configuredPath, const std::filesystem::path& userROMDirectory,
            const std::string& filename, std::initializer_list<std::uintmax_t> acceptedSizes);

        static bool ensureROM(std::string& romPath, const std::filesystem::path& userROMDirectory, const std::string& romName,
            const std::string& destinationName, std::initializer_list<std::uintmax_t> acceptedSizes);

        static bool importROM(ROMType type, const std::filesystem::path& source, const std::filesystem::path& userROMDirectory,
            std::string& installedPath, std::string& error, bool replaceExisting = false);

        static bool canRemoveROM(ROMType type, const std::filesystem::path& userROMDirectory);
        static bool removeROM(ROMType type, const std::filesystem::path& userROMDirectory, std::string& error);

        static std::vector<ROMCandidate> scanROMDirectory(const std::filesystem::path& directory);

    private:
        static std::string browseForROM();
};

#endif // ROMMANAGER_H
