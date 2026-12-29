// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef APPLICATIONPATHS_H
#define APPLICATIONPATHS_H

#include <filesystem>
#include <string>

class ApplicationPaths
{
    public:
        ApplicationPaths();
        ~ApplicationPaths() = default;

        bool initialize();

        inline const std::string& getLastError() const { return lastError; }

        // Application directories
        inline const std::filesystem::path& getExecutableDirectory() const { return executableDirectory; }
        inline const std::filesystem::path& getResourceDirectory() const { return resourceDirectory; }
        inline const std::filesystem::path& getROMDirectory() const { return romDirectory; }
        inline const std::filesystem::path& getUserROMDirectory() const { return userROMDirectory; }

        // User directories
        inline const std::filesystem::path& getConfigDirectory() const { return configDirectory; }
        inline const std::filesystem::path& getDataDirectory() const { return dataDirectory; }
        inline const std::filesystem::path& getStateDirectory() const { return stateDirectory; }

        // Configuration files
        std::filesystem::path getDefaultConfigFile() const;
        std::filesystem::path getConfigFile() const;
        std::filesystem::path getSIDConfigFile() const;
        std::filesystem::path getImGuiConfigFile() const;
        std::filesystem::path resolveROMPath(const std::filesystem::path& path) const;

        // Logging
        std::filesystem::path getLogDirectory() const;
        std::filesystem::path getLogFile() const;

        inline bool isPortable() const { return portableMode; }
        inline bool isDevelopment() const { return developmentMode; }

    private:
        std::filesystem::path executableDirectory;
        std::filesystem::path resourceDirectory;
        std::filesystem::path romDirectory;
        std::filesystem::path userROMDirectory;

        std::filesystem::path defaultConfigDirectory;
        std::filesystem::path configDirectory;
        std::filesystem::path dataDirectory;
        std::filesystem::path stateDirectory;

        bool portableMode;
        bool developmentMode;

        std::string lastError;

        bool fail(const std::string& message);

        bool initializePaths();
        bool initializeDevelopmentPaths();
        bool createDirectories();
        bool initializeConfiguration();

        static std::filesystem::path getEnvironmentPath(const char* variable);
};

#endif // APPLICATIONPATHS_H
