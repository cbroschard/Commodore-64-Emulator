// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef UIBRIDGE_H
#define UIBRIDGE_H

#include <atomic>
#include <functional>
#include <string>
#include "EmulatorUI.h"
#include "ExpansionManager.h"
#include "Common/MediaError.h"

class MediaManager;
class InputManager;

class UIBridge
{
    public:
        using VoidFn            = std::function<void()>;
        using ResetFn           = std::function<MediaLoadResult()>;
        using DebuggerStateFn   = std::function<EmulatorUI::DebuggerViewState()>;
        using StateFn           = std::function<bool(const std::string&)>;
        using StringFn          = std::function<void(const std::string&)>;
        using BoolFn            = std::function<bool()>;
        using UInt32Fn          = std::function<uint32_t()>;
        using SetUInt32Fn       = std::function<void(uint32_t)>;
        using SIDConfigsFn      = std::function<std::vector<EmulatorUI::SIDConfigView>()>;
        using SetSIDMutedFn     = std::function<bool(uint8_t, bool)>;
        using SetSIDVolumeFn    = std::function<bool(uint8_t, uint8_t)>;
        using SetSIDPanningFn   = std::function<bool(uint8_t, int8_t)>;
        using SetSIDEnabledFn   = std::function<bool(uint8_t, bool)>;
        using SetSIDModelFn     = std::function<bool(uint8_t, bool)>;
        using SetSIDAddressFn   = std::function<bool(uint8_t, uint16_t)>;
        using AddSIDFn          = std::function<bool(uint8_t, uint16_t, bool)>;
        using RemoveSIDFn       = std::function<bool(uint8_t)>;
        using SetROMPathFn      = std::function<void(ROMType, const std::string&)>;

        UIBridge(EmulatorUI& ui,
         ExpansionManager& expansionManager,
         MediaManager* media,
         InputManager* input,
         std::atomic<bool>& uiPaused,
         std::atomic<bool>& running,
         StateFn saveState,
         StateFn loadState,
         ResetFn warmReset,
         ResetFn coldReset,
         StringFn setVideoMode,
         VoidFn enterMonitor,
         VoidFn stepInstruction,
         BoolFn isPal,
         BoolFn isMonitorOpen,
         SIDConfigsFn getSIDConfigs,
         SetSIDMutedFn setSIDMuted,
         SetSIDVolumeFn setSIDVolume,
         SetSIDPanningFn setSIDPanning,
         SetSIDEnabledFn setSIDEnabled,
         SetSIDModelFn setSIDChipModel,
         SetSIDAddressFn setSIDAddress,
         AddSIDFn addSID,
         RemoveSIDFn removeSID,
         DebuggerStateFn getDebuggerState,
         SetROMPathFn setROMPath);

        virtual ~UIBridge();

        EmulatorUI::MediaViewState buildMediaViewState() const;
        void processCommands();

        inline void setMedia(MediaManager* m) { media_ = m; }
        inline void setInput(InputManager* i) { input_ = i; }

        inline bool isManuallyPaused() const { return manualPaused_; }
        void toggleManualPause();
        void setManualPause(bool paused);

        bool requestQuit();

    private:
        EmulatorUI& ui_;
        ExpansionManager& expansionManager_;
        MediaManager* media_;
        InputManager* input_;

        std::atomic<bool>& uiPaused_;
        std::atomic<bool>& running_;

        StateFn saveState_;
        StateFn loadState_;
        ResetFn warmReset_;
        ResetFn coldReset_;
        StringFn setVideoMode_;
        VoidFn enterMonitor_;
        VoidFn stepInstruction_;
        BoolFn isPal_;
        SIDConfigsFn getSIDConfigs_;
        SetSIDMutedFn setSIDMuted_;
        SetSIDVolumeFn setSIDVolume_;
        SetSIDPanningFn setSIDPanning_;
        SetSIDEnabledFn setSIDEnabled_;
        SetSIDModelFn setSIDChipModel_;
        SetSIDAddressFn setSIDAddress_;
        AddSIDFn addSID_;
        RemoveSIDFn removeSID_;
        DebuggerStateFn getDebuggerState_;
        SetROMPathFn setROMPath_;

        bool manualPaused_;
        bool dialogPaused_;
        BoolFn isMonitorOpen_;

        void refreshPauseState();

        void reportSIDError(uint8_t id, const std::string& reason, MediaOperation operation);
        void reportPeripheralError(MediaType type, const std::string& reason, MediaOperation operation);
};

#endif // UIBRIDGE_H
