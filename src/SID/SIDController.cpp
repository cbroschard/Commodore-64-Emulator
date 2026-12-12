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

bool SIDController::setSIDEnabled(uint8_t id, bool enabled)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return false;
    }

    const SIDManager::SIDConfig *config = sidManager.getSIDConfig(id);

    if (!config)
        return false;

    if (config->enabled == enabled)
        return true;

    if (!sidManager.setSIDEnabled(id, enabled))
        return false;

    sidManager.clearAudioBuffers();
    sidManager.synchronizeAudioTiming();

    audioOutput.clearQueuedAudio();
    return true;
}

bool SIDController::setSIDModel(uint8_t id, SIDModel model)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return false;
    }

    const SIDManager::SIDConfig *config = sidManager.getSIDConfig(id);

    if (!config)
        return false;

    if (config->model == model)
        return true;

    if (!sidManager.setSIDModel(id, model))
        return false;

    sidManager.clearAudioBuffers();

    audioOutput.clearQueuedAudio();
    return true;
}
