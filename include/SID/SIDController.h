// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SIDCONTROLLER_H
#define SIDCONTROLLER_H

#include <cstdint>
#include <string>
#include "SID/SIDManager.h"

class AudioOutput;

class SIDController
{
    public:
        SIDController(AudioOutput& audioInstance, SIDManager& sidManagerInstance);
        ~SIDController();

        // CHIP Management
        bool addSID(const SIDManager::SIDConfig& config);
        bool removeSID(uint8_t id);

        // Setters
        bool setSIDEnabled(uint8_t id, bool enabled);
        bool setSIDModel(uint8_t id, SIDModel model);
        bool setSIDAddress(uint8_t id, uint16_t address);
        bool setSIDVolume(uint8_t id, uint8_t volume);
        bool setSIDPanning(uint8_t id, int8_t panning);
        bool setSIDMuted(uint8_t id, bool muted);

        // Audio Diagnostics
        std::string dumpSIDAudioStats(uint8_t id) const;
        bool resetSIDAudioStats(uint8_t id);

        bool recoverAudioSynchronization();

    private:
        AudioOutput& audioOutput;
        SIDManager& sidManager;
};

#endif // SIDCONTROLLER_H
