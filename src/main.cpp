// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <boost/version.hpp>
#include <boost/program_options.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "Common/ApplicationLogger.h"
#include "Common/ApplicationPaths.h"
#include "Common/ErrorReporter.h"
#include "Common/JoystickMapping.h"
#include "Common/PaddlesMapping.h"
#include "Common/ROMManager.h"
#include "Computer.h"
#include "Version.h"

namespace po = boost::program_options;

// Forward declarations
static JoystickMapping parseJoystickConfig(const std::string& config);
static PaddlesMapping parsePaddlesConfig(const std::string& config);
static std::vector<std::string> splitCSV(const std::string& input);

static po::options_description get_config_file_options()
{
    po::options_description desc("Configuration File Options");
    desc.add_options()
        ("c64.Video.MODE", po::value<std::string>()->required(), "Video Mode NTSC or PAL")
        ("c64.Kernal.ROM", po::value<std::string>()->default_value("kernal"), "Full path and filename of the C64 Kernal to load")
        ("c64.BASIC.ROM", po::value<std::string>()->default_value("basic"), "Full path and filename of the C64 BASIC ROM to load")
        ("c64.CHAR.ROM", po::value<std::string>()->default_value("chargen"), "Full path and filename of the C64 CHAR ROM to load")
        ("1541.LO.ROM", po::value<std::string>(), "Full path and filename of the 1541 C000 ROM to load")
        ("1541.HI.ROM", po::value<std::string>(), "Full path and filename of the 1541 E000 ROM to load")
        ("1571.ROM", po::value<std::string>(), "Full path and filename of the 1571 ROM to load")
        ("1581.ROM", po::value<std::string>(), "Full path and filename of the 1581 ROM to load")
        ("2031.LO.ROM", po::value<std::string>(), "Full path and filename of the 2031 C000 ROM to load")
        ("2031.HI.ROM", po::value<std::string>(), "Full path and filename of the 2031 E000 ROM to load")
        ("4040.FDC.ROM", po::value<std::string>(), "Full path and filename of the 4040 FDC ROM to load")
        ("4040.LO.ROM", po::value<std::string>(), "Full path and filename of the 4040 D000 ROM to load")
        ("4040.HI.ROM1", po::value<std::string>(), "Full path and filename of the 4040 E000 ROM to load")
        ("4040.HI.ROM2", po::value<std::string>(), "Full path and filename of the 4040 F000 ROM to load")
        ("MPS803.ROM", po::value<std::string>(), "Full path and filename of the MPS-803 ROM to load")
        ("c64.Joy1", po::value<std::string>(), "Joystick 1 key bindings: Up,Down,Left,Right,Fire")
        ("c64.Joy2", po::value<std::string>(), "Joystick 2 key bindings: Up,Down,Left,Right,Fire")
        ("c64.Paddles1", po::value<std::string>(),
         "Paddles 1 key bindings: DecreaseX,IncreaseX,DecreaseY,IncreaseY,ButtonX,ButtonY")
        ("c64.Paddles2", po::value<std::string>(),
         "Paddles 2 key bindings: DecreaseX,IncreaseX,DecreaseY,IncreaseY,ButtonX,ButtonY")
        ("c64.SID.Model", po::value<std::string>(), "SID CHIP Model: 6581 8580");

    return desc;
}

class ROMSetupSDLContext
{
    public:
        ROMSetupSDLContext()
        {
            initialized = SDL_InitSubSystem(SDL_INIT_VIDEO);
        }

        ~ROMSetupSDLContext()
        {
            if (initialized)
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }

        bool isInitialized() const { return initialized; }

        ROMSetupSDLContext(const ROMSetupSDLContext&) = delete;

        ROMSetupSDLContext& operator=(const ROMSetupSDLContext&) = delete;

    private:
        bool initialized = false;
};

int main(int argc, char* argv[])
{
    ApplicationLogger logger;

    try
    {
        // Initialize application paths
        ApplicationPaths paths;

        if (!paths.initialize())
        {
            ErrorReporter::showFatalError("Unable to initialize application paths:\n\n" + paths.getLastError());
            return 1;
        }

        // Initialize persistent application logging.
        if (!logger.initialize(paths.getLogFile()))
        {
            ErrorReporter::showWarning(
                "Application Logging",
                "Unable to initialize the application log:\n\n" +
                paths.getLogFile().string() +
                "\n\nThe emulator will continue without file logging.");
        }

        std::cout
            << VersionInfo::NAME << '\n'
            << "Version: " << VersionInfo::VERSION << '\n'
            << "Build date: " << VersionInfo::BUILD_DATE << '\n'
            << "Build time: " << VersionInfo::BUILD_TIME << '\n'
            << "Configuration: " << paths.getConfigFile() << '\n'
            << "ROM directory: " << paths.getROMDirectory() << '\n'
            << "User ROM directory: " << paths.getUserROMDirectory() << '\n'
            << "Resource directory: " << paths.getResourceDirectory() << '\n'
            << "Log file: " << paths.getLogFile() << '\n'
            << "Portable mode: "
            << (paths.isPortable() ? "Yes" : "No") << '\n'
            << "Development mode: "
            << (paths.isDevelopment() ? "Yes" : "No")
            << std::endl;

        std::ifstream configFile(paths.getConfigFile());

        if (!configFile)
        {
            ErrorReporter::showFatalError("Unable to open configuration file:\n\n" + paths.getConfigFile().string());
            return 1;
        }

        po::variables_map vmConfig;
        po::options_description configFileOptions = get_config_file_options();

        // Validate required options before moving on
        try
        {
            po::store(po::parse_config_file(configFile, configFileOptions), vmConfig);
            po::notify(vmConfig);
        }
        catch (const po::unknown_option& e)
        {
            ErrorReporter::showFatalError(std::string("Unknown configuration option:\n\n") + e.what());
            return 1;
        }
        catch (const po::required_option& e)
        {
            ErrorReporter::showFatalError(std::string("Missing required configuration option:\n\n") + e.what());
            return 1;
        }

        // Resolve configured ROM paths.
        const auto resolveROM = [&](const char* option)
        {
            return paths.resolveROMPath(vmConfig[option].as<std::string>()).string();
        };

        // Locate required C64 system ROMs.
        const auto& userROMDirectory = paths.getUserROMDirectory();

        const auto findConfiguredROM = [&](ROMType type)
        {
            const auto& definition = ROMManager::getROMDefinition(type);

            std::string configuredPath;

            if (vmConfig.count(definition.configKey))
                configuredPath = resolveROM(definition.configKey);

            return ROMManager::findROM(type, configuredPath, userROMDirectory);
        };

        std::string basicROM = findConfiguredROM(ROMType::BASIC);
        std::string kernalROM = findConfiguredROM(ROMType::KERNAL);
        std::string charROM = findConfiguredROM(ROMType::Character);

        // Launch setup if required ROMs are missing.
        if (basicROM.empty() || kernalROM.empty() || charROM.empty())
        {
            ROMSetupSDLContext setupSDL;

            if (!setupSDL.isInitialized())
            {
                ErrorReporter::showFatalError(std::string("Unable to initialize ROM setup:\n\n") + SDL_GetError());
                return 1;
            }

            if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,
                    "Welcome to Commodore 64 Emulator",
                    "Welcome to Commodore 64 Emulator!\n\n"
                    "This application does not include Commodore ROMs.\n\n"
                    "You must provide the BASIC, KERNAL and "
                    "Character ROM images before continuing.\n\n"
                    "The setup process will help you install them.",
                    nullptr))
            {
                return 1;
            }

            if (!ROMManager::ensureROM(ROMType::BASIC, basicROM, userROMDirectory) || !ROMManager::ensureROM(
                    ROMType::KERNAL, kernalROM, userROMDirectory) || !ROMManager::ensureROM(
                    ROMType::Character, charROM, userROMDirectory))
            {
                std::cout << "[ROM Setup] Setup cancelled or failed.\n";
                return 1;
            }

            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,
                "ROM Setup Complete",
                "All required system ROMs have been installed.\n\n"
                "The emulator will now start.",
                nullptr);
        }

        // Log the selected system ROMs.
        std::cout
            << "[ROM] BASIC: " << basicROM << '\n'
            << "[ROM] KERNAL: " << kernalROM << '\n'
            << "[ROM] Character: " << charROM << '\n';

        // Initialize the emulator only after ROM validation.
        Computer c64(paths.getImGuiConfigFile().string());
        c64.setLogDirectory(paths.getLogDirectory());

        c64.setROMDirectory(userROMDirectory);

        // Provide the ROM Manager with the resolved ROM paths.
        for (const auto& definition : ROMManager::getROMDefinitions())
        {
            std::string romPath;

            switch (definition.type)
            {
                case ROMType::BASIC:
                    romPath = basicROM;
                    break;

                case ROMType::KERNAL:
                    romPath = kernalROM;
                    break;

                case ROMType::Character:
                    romPath = charROM;
                    break;

                default:
                    romPath = findConfiguredROM(definition.type);
                    break;
            }

            c64.setROMManagerPath(definition.type, romPath);
        }

        // Update the video mode
        c64.setVideoMode(vmConfig["c64.Video.MODE"].as<std::string>());

        // Update the C64 object with the locations for
        // memory initialization.
        c64.setBASIC_ROM(basicROM);
        c64.setKernalROM(kernalROM);
        c64.setCHAR_ROM(charROM);

        // Commodore 1541 ROMs
        c64.set1541LoROM(findConfiguredROM(ROMType::D1541Lo));
        c64.set1541HiROM(findConfiguredROM(ROMType::D1541Hi));

        // Commodore 1571 ROM
        c64.set1571ROM(findConfiguredROM(ROMType::D1571));

        // Commodore 1581 ROM
        c64.set1581ROM(findConfiguredROM(ROMType::D1581));

        // Commodore 2031 ROMs
        c64.set2031LoROM(findConfiguredROM(ROMType::D2031Lo));
        c64.set2031HiROM(findConfiguredROM(ROMType::D2031Hi));

        // Commodore 4040 ROMs
        c64.set4040FDCROM(findConfiguredROM(ROMType::D4040FDC));
        c64.set4040LoROM(findConfiguredROM(ROMType::D4040Lo));
        c64.set4040HiROM1(findConfiguredROM(ROMType::D4040Hi1));
        c64.set4040HiROM2(findConfiguredROM(ROMType::D4040Hi2));

        // MPS-803 printer ROM
        c64.setMPS803ROM(findConfiguredROM(ROMType::MPS803));

        if (vmConfig.count("c64.Joy1"))
        {
            auto cfg = parseJoystickConfig(vmConfig["c64.Joy1"].as<std::string>());
            c64.setJoystickConfig(1, cfg);
        }
        else
        {
            JoystickMapping defaults1
            {
                SDL_SCANCODE_W,
                SDL_SCANCODE_S,
                SDL_SCANCODE_A,
                SDL_SCANCODE_D,
                SDL_SCANCODE_SPACE
            };
            c64.setJoystickConfig(1, defaults1);
        }

        if (vmConfig.count("c64.Joy2"))
        {
            auto cfg = parseJoystickConfig(vmConfig["c64.Joy2"].as<std::string>());
            c64.setJoystickConfig(2, cfg);
        }
        else
        {
            JoystickMapping defaults2
            {
                SDL_SCANCODE_UP,
                SDL_SCANCODE_DOWN,
                SDL_SCANCODE_LEFT,
                SDL_SCANCODE_RIGHT,
                SDL_SCANCODE_RETURN
            };
            c64.setJoystickConfig(2, defaults2);
        }

        if (vmConfig.count("c64.Paddles1"))
        {
            auto cfg = parsePaddlesConfig(vmConfig["c64.Paddles1"].as<std::string>());
            c64.setPaddlesConfig(0, cfg);
        }
        else
        {
            PaddlesMapping defaults1
            {
                SDL_SCANCODE_LEFT,
                SDL_SCANCODE_RIGHT,
                SDL_SCANCODE_UP,
                SDL_SCANCODE_DOWN,
                SDL_SCANCODE_SPACE,
                SDL_SCANCODE_RCTRL
            };
            c64.setPaddlesConfig(0, defaults1);
        }

        if (vmConfig.count("c64.Paddles2"))
        {
            auto cfg = parsePaddlesConfig(vmConfig["c64.Paddles2"].as<std::string>());
            c64.setPaddlesConfig(1, cfg);
        }
        else
        {
            PaddlesMapping defaults2
            {
                SDL_SCANCODE_A,
                SDL_SCANCODE_D,
                SDL_SCANCODE_W,
                SDL_SCANCODE_S,
                SDL_SCANCODE_F,
                SDL_SCANCODE_G
            };
            c64.setPaddlesConfig(1, defaults2);
        }

        if (vmConfig.count("c64.SID.Model"))
            c64.setSIDModel(vmConfig["c64.SID.Model"].as<std::string>());

        // Restore saved SID configuration if available.
        const auto sidConfigFile = paths.getSIDConfigFile();

        std::error_code sidConfigError;

        const bool sidConfigExists = std::filesystem::exists(sidConfigFile, sidConfigError);

        if (sidConfigError)
        {
            ErrorReporter::showWarning("SID Configuration", "Unable to check SID configuration file:\n\n" + sidConfigFile.string() +
                "\n\nReason: " + sidConfigError.message());
        }
        else if (sidConfigExists)
        {
            if (c64.loadSIDConfiguration(sidConfigFile.string()))
                std::cout << "[SID] Configuration loaded successfully.\n";
            else
            {
                ErrorReporter::showWarning("SID Configuration", "Unable to load SID configuration:\n\n" + sidConfigFile.string() +
                    "\n\nUsing default SID configuration.");
            }
        }

        // Startup the system
        const bool boot = c64.boot();

        if (!boot)
        {
            ErrorReporter::showFatalError("Unable to boot the Commodore 64 emulator.");
            return 1;
        }

        // Save SID configuration following normal shutdown.
        if (c64.saveSIDConfiguration(sidConfigFile.string()))
            std::cout << "[SID] Configuration saved successfully.\n";
        else
        {
            ErrorReporter::showWarning("SID Configuration", "Unable to save SID configuration:\n\n" + sidConfigFile.string() +
                "\n\nSID settings may not be preserved " "for the next session.");
        }

        return 0;
    }
    catch (const std::runtime_error& error)
    {
        ErrorReporter::showFatalError(std::string("Runtime error:\n\n") + error.what());
        return 1;
    }
    catch (const std::exception& error)
    {
        ErrorReporter::showFatalError(std::string("Unexpected application error:\n\n") + error.what());
        return 1;
    }
    catch (...)
    {
        ErrorReporter::showFatalError("An unknown application error occurred.");
        return 1;
    }
}

JoystickMapping parseJoystickConfig(const std::string& config)
{
    JoystickMapping jm{};
    const auto tokens = splitCSV(config);

    if (tokens.size() != 5)
        throw std::runtime_error("Joystick config must have 5 keys: Up,Down,Left,Right,Fire");

    jm.up    = SDL_GetScancodeFromName(tokens[0].c_str());
    jm.down  = SDL_GetScancodeFromName(tokens[1].c_str());
    jm.left  = SDL_GetScancodeFromName(tokens[2].c_str());
    jm.right = SDL_GetScancodeFromName(tokens[3].c_str());
    jm.fire  = SDL_GetScancodeFromName(tokens[4].c_str());

    if (jm.up == SDL_SCANCODE_UNKNOWN ||
        jm.down == SDL_SCANCODE_UNKNOWN ||
        jm.left == SDL_SCANCODE_UNKNOWN ||
        jm.right == SDL_SCANCODE_UNKNOWN ||
        jm.fire == SDL_SCANCODE_UNKNOWN)
    {
        throw std::runtime_error("Invalid key name in joystick config: " + config);
    }

    return jm;
}

PaddlesMapping parsePaddlesConfig(const std::string& config)
{
    PaddlesMapping pm{};

    const auto tokens = splitCSV(config);

    if (tokens.size() != 6)
        throw std::runtime_error("Invalid key name in paddles config: " + config);

    pm.decreaseX = SDL_GetScancodeFromName(tokens[0].c_str());
    pm.increaseX = SDL_GetScancodeFromName(tokens[1].c_str());
    pm.decreaseY = SDL_GetScancodeFromName(tokens[2].c_str());
    pm.increaseY = SDL_GetScancodeFromName(tokens[3].c_str());
    pm.buttonX   = SDL_GetScancodeFromName(tokens[4].c_str());
    pm.buttonY   = SDL_GetScancodeFromName(tokens[5].c_str());

    if (pm.decreaseX == SDL_SCANCODE_UNKNOWN ||
        pm.increaseX == SDL_SCANCODE_UNKNOWN ||
        pm.decreaseY == SDL_SCANCODE_UNKNOWN ||
        pm.increaseY == SDL_SCANCODE_UNKNOWN ||
        pm.buttonX   == SDL_SCANCODE_UNKNOWN ||
        pm.buttonY   == SDL_SCANCODE_UNKNOWN)
    {
        throw std::runtime_error("Invalid key name in joystick config: " + config);
    }

    return pm;
}

std::vector<std::string> splitCSV(const std::string& input)
{
    std::vector<std::string> tokens;
    std::istringstream ss(input);
    std::string item;

    while (std::getline(ss, item, ','))
    {
        const size_t start = item.find_first_not_of(" \t");
        const size_t end   = item.find_last_not_of(" \t");

        if (start != std::string::npos)
        {
            tokens.push_back(item.substr(start, end - start + 1));
        }
        else
        {
            tokens.emplace_back("");
        }
    }

    return tokens;
}
