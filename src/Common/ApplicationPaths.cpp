// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cstdlib>
#include <iostream>
#include <SDL3/SDL.h>
#include "Common/ApplicationPaths.h"

namespace fs = std::filesystem;

ApplicationPaths::ApplicationPaths() :
    portableMode(false),
    developmentMode(false)
{

}

bool ApplicationPaths::initialize()
{
    try
    {
        if (!initializePaths())
            return false;

        if (!createDirectories())
            return false;

        if (!initializeConfiguration())
            return false;

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "[ApplicationPaths] " << e.what() << std::endl;
        return false;
    }
}

fs::path ApplicationPaths::getEnvironmentPath(const char* variable)
{
    const char* value = std::getenv(variable);

    if (value && *value)
        return fs::path(value);

    return {};
}

bool ApplicationPaths::initializePaths()
{
    // Locate the executable independently of the
    // current working directory.
    const char* basePath = SDL_GetBasePath();

    if (!basePath)
    {
        std::cerr << "[ApplicationPaths] "
                  << SDL_GetError() << std::endl;

        return false;
    }

    executableDirectory = fs::path(basePath);

    // Check for explicit portable mode.
    portableMode = fs::exists(executableDirectory / "portable.flag");

    #if defined(COMMODORE_DEVELOPMENT_BUILD)

        if (!portableMode)
            return initializeDevelopmentPaths();

    #endif

    if (portableMode)
    {
        resourceDirectory = executableDirectory;
        defaultConfigDirectory = executableDirectory;
        configDirectory = executableDirectory;

        dataDirectory = executableDirectory / "data";
        stateDirectory = executableDirectory / "state";
    }
    else
    {
#if defined(_WIN32)

        // Windows installation
        resourceDirectory = executableDirectory;
        defaultConfigDirectory = executableDirectory;

        const fs::path appData =
            getEnvironmentPath("APPDATA");

        const fs::path localAppData =
            getEnvironmentPath("LOCALAPPDATA");

        if (appData.empty() || localAppData.empty())
            return false;

        configDirectory = appData / "Commodore";
        dataDirectory = localAppData / "Commodore";
        stateDirectory = dataDirectory / "state";

#elif defined(__linux__)

        // Linux installation
        resourceDirectory = "/usr/share/commodore";
        defaultConfigDirectory = "/etc/commodore";

        const fs::path home =
            getEnvironmentPath("HOME");

        if (home.empty() || !home.is_absolute())
            return false;

        fs::path configHome =
            getEnvironmentPath("XDG_CONFIG_HOME");

        fs::path dataHome =
            getEnvironmentPath("XDG_DATA_HOME");

        fs::path stateHome =
            getEnvironmentPath("XDG_STATE_HOME");

        if (!configHome.is_absolute())
            configHome = home / ".config";

        if (!dataHome.is_absolute())
            dataHome = home / ".local" / "share";

        if (!stateHome.is_absolute())
            stateHome = home / ".local" / "state";

        configDirectory = configHome / "commodore";
        dataDirectory = dataHome / "commodore";
        stateDirectory = stateHome / "commodore";

#else

        std::cerr << "[ApplicationPaths] "
                  << "Unsupported operating system."
                  << std::endl;

        return false;

#endif
    }

    romDirectory = resourceDirectory / "roms";

    return true;
}

bool ApplicationPaths::initializeDevelopmentPaths()
{
    const fs::path workingDirectory = fs::current_path();

    // Preserve the existing development behavior.
    resourceDirectory = workingDirectory;
    defaultConfigDirectory = workingDirectory;
    configDirectory = workingDirectory;

    dataDirectory = workingDirectory / "data";
    stateDirectory = workingDirectory / "state";

    romDirectory = resourceDirectory / "roms";

    developmentMode = true;

    return true;
}

bool ApplicationPaths::createDirectories()
{
    fs::create_directories(configDirectory);
    fs::create_directories(dataDirectory);
    fs::create_directories(stateDirectory);

    return true;
}

bool ApplicationPaths::initializeConfiguration()
{
    const fs::path userConfig = getConfigFile();
    const fs::path defaultConfig = getDefaultConfigFile();

    // Preserve an existing user configuration.
    if (fs::is_regular_file(userConfig))
        return true;

    // Verify that a default configuration is available.
    if (!fs::is_regular_file(defaultConfig))
    {
        std::cerr << "[ApplicationPaths] " << "Default configuration not found: " << defaultConfig << std::endl;
        return false;
    }

    // Development and portable configurations may
    // already use the same file.
    if (userConfig == defaultConfig)
        return true;

    // Copy the default configuration without
    // overwriting existing user settings.
    fs::copy_file(defaultConfig, userConfig, fs::copy_options::skip_existing);

    if (!fs::is_regular_file(userConfig))
    {
        std::cerr << "[ApplicationPaths] " << "Unable to initialize configuration: " << userConfig << std::endl;
        return false;
    }

    std::cout << "[ApplicationPaths] " << "User configuration initialized: " << userConfig << std::endl;
    return true;
}

fs::path ApplicationPaths::getDefaultConfigFile() const
{
    return defaultConfigDirectory / "commodore.cfg";
}

fs::path ApplicationPaths::getConfigFile() const
{
    return configDirectory / "commodore.cfg";
}

fs::path ApplicationPaths::getSIDConfigFile() const
{
    return configDirectory / "sid.cfg";
}

fs::path ApplicationPaths::getImGuiConfigFile() const
{
    return configDirectory / "imgui.ini";
}

fs::path ApplicationPaths::resolveROMPath(const fs::path& path) const
{
    if (path.empty())
        return {};

    // Preserve explicitly configured absolute paths.
    if (path.is_absolute())
        return path.lexically_normal();

    // Support existing resource-relative paths.
    const fs::path resourcePath = resourceDirectory / path;

    if (fs::is_regular_file(resourcePath))
        return resourcePath.lexically_normal();

    // Resolve filenames relative to the ROM directory.
    return (romDirectory / path).lexically_normal();
}
