// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef ROMSETUPWIZARD_H
#define ROMSETUPWIZARD_H

#include <atomic>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <SDL3/SDL.h>
#include <string>
#include "Common/ROMManager.h"

class ROMSetupWizard
{
    public:
        ROMSetupWizard(
            const std::filesystem::path& userROMDirectory, const std::string& basicROM, const std::string& kernalROM,
                const std::string& characterROM);

        ~ROMSetupWizard();

        ROMSetupWizard(const ROMSetupWizard&) = delete;
        ROMSetupWizard& operator=(const ROMSetupWizard&) = delete;

        bool run();

        const std::string& getBasicROM() const;
        const std::string& getKernalROM() const;
        const std::string& getCharacterROM() const;

        void setPeripheralROMPath(ROMType type, const std::string& path);
        std::string getPeripheralROMPath(ROMType type) const;

    private:
        enum class Page
        {
            Welcome,
            SystemROMs,
            PeripheralROMs,
            Finish
        };

        std::filesystem::path userROMDirectory_;

        std::string basicROM_;
        std::string kernalROM_;
        std::string characterROM_;

        Page currentPage_ = Page::Welcome;

        bool completed_ = false;
        bool cancelled_ = false;

        // Cached ROM validation results.
        bool basicReady_ = false;
        bool kernalReady_ = false;
        bool characterReady_ = false;

        // Optional peripheral ROM paths and validation status.
        struct PeripheralROMStatus
        {
            std::string path;
            bool ready = false;
        };

        std::map<ROMType, PeripheralROMStatus> peripheralROMs_;

        // Inline ROM installation messages.
        std::string errorMessage_;
        std::string successMessage_;

        // Parent window for native file dialogs.
        SDL_Window* setupWindow_ = nullptr;

        // Asynchronous file selection state.
        struct FileDialogResult
        {
            std::atomic<bool> completed{false};

            std::string selectedPath;
            std::string error;
        };

        std::shared_ptr<FileDialogResult> fileDialogResult_;

        ROMType selectedROMType_ = ROMType::BASIC;

        // Native dialog selection mode.
        enum class DialogMode
        {
            ROMFile,
            ROMDirectory
        };

        DialogMode dialogMode_ = DialogMode::ROMFile;

        bool requiredROMsReady() const;

        // Wizard layout
        void renderWizard();
        void renderSidebar();
        void renderNavigation();

        // Wizard pages
        void renderWelcomePage();
        void renderSystemROMsPage();
        void renderPeripheralROMsPage();
        void renderFinishPage();

        // Navigation
        bool canGoNext() const;
        void goNext();
        void goBack();

        // ROM validation and installation.
        void refreshROMStatus();
        void renderROMRow(ROMType type, const std::string& path, bool ready);
        void browseForROM(ROMType type);
        void processFileDialog();
        void installROM(ROMType type, const std::string& path);

        void refreshPeripheralROMStatus();
        void updateROMPath(ROMType type, const std::string& path);
        void renderStatusMessages();

        // Native file dialog callback.
        static void SDLCALL fileDialogCallback(void* userdata, const char* const* filelist, int filter);

        // Automatic ROM directory scanning.
        void browseForROMDirectory();
        void scanROMDirectory(const std::string& directory);
        bool isROMReady(ROMType type) const;

        // Completion page helpers.
        void renderSystemROMSummary();
        void renderPeripheralSummary();
        void renderDeviceSummary(const char* deviceName, std::initializer_list<ROMType> requiredROMs);
};

#endif // ROMSETUPWIZARD_H
