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

class ROMManager
{
    public:
        ROMManager() = delete;

        static bool validateROMFile(const std::filesystem::path& path, std::initializer_list<std::uintmax_t> acceptedSizes);

        static std::string findROM(const std::string& configuredPath, const std::filesystem::path& userROMDirectory,
            const std::string& filename, std::initializer_list<std::uintmax_t> acceptedSizes);

        static bool ensureROM(std::string& romPath, const std::filesystem::path& userROMDirectory, const std::string& romName,
            const std::string& destinationName, std::initializer_list<std::uintmax_t> acceptedSizes);

    private:
        static std::string browseForROM();
};

#endif // ROMMANAGER_H
