// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <array>
#include <boost/program_options.hpp>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <system_error>
#include "SID/SIDConfiguration.h"

bool SIDConfiguration::save(const std::string& filename, const std::vector<SIDManager::SIDConfig>& configs)
{
    namespace fs = std::filesystem;

    const fs::path targetPath(filename);
    fs::path tempPath = targetPath;

    tempPath += ".tmp";

    std::error_code ec;

    // Write to a temporary file first.
    std::ofstream file(tempPath, std::ios::out | std::ios::trunc);

    if (!file.is_open())
    {
        std::cerr
            << "[SIDConfiguration] Unable to open temporary file: "
            << tempPath << '\n';

        return false;
    }

    for (const auto& config : configs)
    {
        file << "[SID"
             << static_cast<int>(config.id)
             << "]\n";

        file << "Model="
             << (config.model == SIDModel::MOS8580
                 ? "8580" : "6581")
             << '\n';

        file << "Address=0x"
             << std::uppercase
             << std::hex
             << std::setw(4)
             << std::setfill('0')
             << static_cast<unsigned int>(config.baseAddress)
             << std::dec
             << '\n';

        file << "Enabled="
             << config.enabled
             << '\n';

        file << "Volume="
             << static_cast<int>(config.volume)
             << '\n';

        file << "Panning="
             << static_cast<int>(config.panning)
             << '\n';

        file << "Muted="
             << config.muted
             << '\n';

        file << '\n';
    }

    file.flush();
    file.close();

    // Ensure writing completed successfully.
    if (file.fail())
    {
        std::cerr
            << "[SIDConfiguration] Failed to write: "
            << tempPath << '\n';

        fs::remove(tempPath, ec);

        return false;
    }

    // Replace the original configuration.
    fs::rename(tempPath, targetPath, ec);

    if (ec)
    {
        std::cerr
            << "[SIDConfiguration] Unable to replace configuration: "
            << ec.message() << '\n';

        std::error_code cleanupError;

        fs::remove(tempPath, cleanupError);

        return false;
    }

    return true;
}

bool SIDConfiguration::load(const std::string& filename, std::vector<SIDManager::SIDConfig>& configs)
{
    namespace po = boost::program_options;

    std::ifstream file(filename);

    if (!file.is_open())
        return false;

    try
    {
        po::options_description options("SID Configuration");

        // Register supported configuration options.
        for (int id = 0; id < 8; ++id)
        {
            const std::string prefix = "SID" + std::to_string(id) + ".";

            options.add_options()
                ((prefix + "Model").c_str(),
                 po::value<std::string>())

                ((prefix + "Address").c_str(),
                 po::value<std::string>())

                ((prefix + "Enabled").c_str(),
                 po::value<int>())

                ((prefix + "Volume").c_str(),
                 po::value<int>())

                ((prefix + "Panning").c_str(),
                 po::value<int>())

                ((prefix + "Muted").c_str(),
                 po::value<int>());
        }

        po::variables_map vm;

        po::store(po::parse_config_file(file, options), vm);
        po::notify(vm);

        std::vector<SIDManager::SIDConfig> loadedConfigs;

        for (int id = 0; id < 8; ++id)
        {
            const std::string prefix = "SID" + std::to_string(id) + ".";

            // Determine whether this SID section exists.
            const bool present =
                vm.count(prefix + "Model") ||
                vm.count(prefix + "Address") ||
                vm.count(prefix + "Enabled") ||
                vm.count(prefix + "Volume") ||
                vm.count(prefix + "Panning") ||
                vm.count(prefix + "Muted");

            if (!present)
                continue;

            // All fields must be present.
            if (!vm.count(prefix + "Model") ||
                !vm.count(prefix + "Address") ||
                !vm.count(prefix + "Enabled") ||
                !vm.count(prefix + "Volume") ||
                !vm.count(prefix + "Panning") ||
                !vm.count(prefix + "Muted"))
            {
                return false;
            }

            SIDManager::SIDConfig config;

            config.id = static_cast<uint8_t>(id);

            // Validate SID model.
            const std::string model = vm[prefix + "Model"].as<std::string>();

            if (model == "6581")
                config.model = SIDModel::MOS6581;
            else if (model == "8580")
                config.model = SIDModel::MOS8580;
            else
                return false;

            // Validate base address.
            const std::string addressString = vm[prefix + "Address"].as<std::string>();

            if (addressString.empty() ||
                addressString.front() == '-' ||
                addressString.front() == '+' ||
                std::isspace(static_cast<unsigned char>(
                    addressString.front())))
            {
                return false;
            }

            std::size_t parsed = 0;

            const unsigned long address = std::stoul(addressString, &parsed, 0);

            if (parsed != addressString.size() || address > 0xFFFF)
                return false;

            config.baseAddress = static_cast<uint16_t>(address);

            // Validate numeric configuration values.
            const int enabled = vm[prefix + "Enabled"].as<int>();
            const int volume = vm[prefix + "Volume"].as<int>();

            const int panning = vm[prefix + "Panning"].as<int>();
            const int muted = vm[prefix + "Muted"].as<int>();

            if (enabled != 0 && enabled != 1)
                return false;

            if (volume < 0 || volume > 100)
                return false;

            if (panning < -100 || panning > 100)
                return false;

            if (muted != 0 && muted != 1)
                return false;

            config.enabled = (enabled == 1);
            config.volume = static_cast<uint8_t>(volume);
            config.panning = static_cast<int8_t>(panning);
            config.muted = (muted == 1);

            loadedConfigs.push_back(config);
        }

        // A valid configuration must contain a primary SID.
        if (loadedConfigs.empty() || loadedConfigs.front().id != 0)
            return false;

        // Reuse SIDManager's existing hardware validation.
        SIDManager validator(44100.0, VideoMode::PAL);

        const auto& primary = loadedConfigs.front();

        if (primary.baseAddress != 0xD400 || !primary.enabled)
            return false;

        for (const auto& config : loadedConfigs)
        {
            if (config.id == 0)
                continue;

            if (!validator.addSID(config))
                return false;
        }

        // Only replace the output after successful validation.
        configs.swap(loadedConfigs);

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr
            << "[SIDConfiguration] Failed to load "
            << filename << ": "
            << e.what() << '\n';

        return false;
    }
}
