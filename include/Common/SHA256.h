// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SHA256_H
#define SHA256_H

#include <filesystem>
#include <span>
#include <cstdint>
#include <string>

class SHA256
{
    public:
        SHA256() = delete;

        static std::string calculate(
            std::span<const uint8_t> data);

        static std::string calculateFile(
            const std::filesystem::path& path);
};

#endif // SHA256_H
