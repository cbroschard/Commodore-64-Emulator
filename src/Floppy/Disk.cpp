// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include "Floppy/Disk.h"

Disk::Disk() = default;

Disk::~Disk() = default;

bool Disk::loadDiskImage(const std::string& imagePath)
{
    std::ifstream file(imagePath, std::ios::binary | std::ios::ate);

    if (!file.is_open())
    {
        std::cerr << "Failed to open file: " << imagePath << std::endl;
        return false;
    }

    const std::streamoff size = file.tellg();

    constexpr std::streamoff MAX_DISK_IMAGE_SIZE = 32 * 1024 * 1024;

    if (size <= 0 || size > MAX_DISK_IMAGE_SIZE)
    {
        std::cerr
            << "[Disk] Invalid or unsupported disk image size: "
            << imagePath << '\n';

        return false;
    }

    if (!file.seekg(0, std::ios::beg))
    {
        std::cerr
            << "[Disk] Unable to seek disk image: "
            << imagePath << '\n';

        return false;
    }

    fileImageBuffer.resize(static_cast<size_t>(size));

    if (!file.read(reinterpret_cast<char*>(fileImageBuffer.data()), static_cast<std::streamsize>(size)))
    {
        std::cerr << "Failed to read file: " << imagePath << std::endl;

        fileImageBuffer.clear();

        return false;
    }

    file.close();

    if (!validateDiskImage())
    {
        std::cerr
            << "Failed to validate the disk image, not a valid image! "
            << imagePath << std::endl;

        fileImageBuffer.clear();

        return false;
    }

    //
    // Determine whether the backing image can actually be written.
    //
    // std::ios::in | std::ios::out does NOT truncate the file.
    //
    std::fstream writeTest(imagePath, std::ios::binary | std::ios::in | std::ios::out);

    writeProtected = !writeTest.is_open();

    if (writeTest.is_open())
        writeTest.close();

    return true;
}

bool Disk::saveDiskImage(const std::string& imagePath)
{
    namespace fs = std::filesystem;

    if (fileImageBuffer.empty())
        return false;

    if (fileImageBuffer.size() > static_cast<size_t>(std::numeric_limits<std::streamsize>::max()))
        return false;

    const fs::path destination(imagePath);

    fs::path tempDirectory = destination;
    tempDirectory += ".saving";

    const fs::path tempPath = tempDirectory / "disk.tmp";

    std::error_code ec;

    if (!fs::create_directory(tempDirectory, ec) || ec)
    {
        std::cerr
            << "[Disk] Unable to reserve temporary directory: "
            << tempDirectory << '\n';

        return false;
    }

    auto cleanup = [&]()
    {
        std::error_code cleanupError;

        fs::remove(tempPath, cleanupError);

        cleanupError.clear();
        fs::remove(tempDirectory, cleanupError);
    };

    try
    {
        std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);

        if (!file)
        {
            cleanup();
            return false;
        }

        file.write(reinterpret_cast<const char*>(fileImageBuffer.data()), static_cast<std::streamsize>(fileImageBuffer.size()));

        file.flush();

        const bool writeSuccessful = file.good();

        file.close();

        if (!writeSuccessful || file.fail())
        {
            cleanup();
            return false;
        }

        ec.clear();

        fs::rename(tempPath, destination, ec);

        if (ec)
        {
            std::cerr
                << "[Disk] Unable to replace disk image: "
                << imagePath << ": "
                << ec.message() << '\n';

            cleanup();
            return false;
        }

        cleanup();

        return true;
    }
    catch (...)
    {
        cleanup();

        std::cerr
            << "[Disk] Unexpected disk save failure: "
            << imagePath << '\n';

        return false;
    }
}

bool Disk::hasRawTrack(size_t halfTrack) const
{
    (void)halfTrack;
    return false;
}

bool Disk::readRawTrack(size_t halfTrack, GCRTrackStream& outTrack) const
{
    (void)halfTrack;
    (void)outTrack;
    return false;
}

 bool Disk::writeRawTrack(size_t halfTrack, const GCRTrackStream& track)
 {
     (void)halfTrack;
     (void)track;
     return false;
 }
