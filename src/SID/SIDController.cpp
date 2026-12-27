// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iostream>
#include "AudioOutput.h"
#include "SID/SID.h"
#include "SID/SIDController.h"

SIDController::SIDController(AudioOutput& audioInstance, SIDManager& sidManagerInstance) :
    audioOutput(audioInstance),
    sidManager(sidManagerInstance)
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

bool SIDController::setSIDAddress(uint8_t id, uint16_t address)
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

    if (config->baseAddress == address)
        return true;

     return sidManager.setSIDAddress(id, address);
}

bool SIDController::setSIDVolume(uint8_t id, uint8_t volume)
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

    if (config->volume == volume)
        return true;

    return sidManager.setSIDVolume(id, volume);
}

bool SIDController::setSIDPanning(uint8_t id, int8_t panning)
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

    if (config->panning == panning)
        return true;

    return sidManager.setSIDPanning(id, panning);
}

bool SIDController::setSIDMuted(uint8_t id, bool muted)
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

    if (config->muted == muted)
        return true;

    return sidManager.setSIDMuted(id, muted);
}

std::string SIDController::dumpSIDAudioStats(uint8_t id) const
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
        return "Error: Unable to lock audio stream.\n";

    const auto* chip = sidManager.getSID(id);

    if (!chip)
        return "Error: SID is not installed.\n";

    return chip->dumpAudioStats();
}

bool SIDController::resetSIDAudioStats(uint8_t id)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
        return false;

    auto* chip = sidManager.getSID(id);

    if (!chip)
        return false;

    chip->resetAudioStats();

    return true;
}

bool SIDController::recoverAudioSynchronization()
{
    if (sidManager.isAudioTimingSynchronized())
        return true;

    AudioOutput::AudioLockGuard audioGuard(audioOutput);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return false;
    }

    sidManager.clearAudioBuffers();
    sidManager.synchronizeAudioTiming();

    audioOutput.clearQueuedAudio();
    return sidManager.isAudioTimingSynchronized();
}
