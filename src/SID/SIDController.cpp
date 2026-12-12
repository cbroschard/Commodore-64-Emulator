// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iostream>
#include "AudioOutput.h"
#include "SID/SIDController.h"

SIDController::SIDController(AudioOutput& audioOutput, SIDManager& sidManager) :
    audioOutput(audioOutput),
    sidManager(sidManager)
{

}

SIDController::~SIDController() = default;

bool SIDController::addSID(const SIDManager::SIDConfig& config)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return false;
    }

    if (!sidManager.addSID(config))
        return false;

    sidManager.clearAudioBuffers();
    sidManager.synchronizeAudioTiming();

    audioOutput.clearQueuedAudio();
    return true;
}

bool SIDController::removeSID(uint8_t id)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return false;
    }

    if (!sidManager.removeSID(id))
        return false;

    sidManager.clearAudioBuffers();
    sidManager.synchronizeAudioTiming();

    audioOutput.clearQueuedAudio();
    return true;
}
