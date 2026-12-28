// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <array>
#include "AudioOutput.h"
#include "SID/SID.h"
#include "SID/SIDManager.h"

namespace
{
    void SDLCALL audioCallback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int totalAmount)
    {
        (void)totalAmount;

        auto* audioOutput = static_cast<AudioOutput*>(userdata);

        if (!audioOutput || !stream || additionalAmount <= 0)
            return;

        constexpr int channels = 2;
        constexpr int bytesPerFrame = sizeof(Sint16) * channels;
        constexpr int framesPerBlock = 2048;

        std::array<Sint16, framesPerBlock * channels> buffer;

        int remainingFrames = additionalAmount / bytesPerFrame;

        while (remainingFrames > 0)
        {
            const int framesToGenerate = std::min(remainingFrames, framesPerBlock);
            const int bytesToGenerate = framesToGenerate * bytesPerFrame;

            audioOutput->fillAudioBuffer(reinterpret_cast<Uint8*>(buffer.data()), bytesToGenerate);

            if (!SDL_PutAudioStreamData(stream, buffer.data(), bytesToGenerate))
            {
                SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't provide audio data: %s", SDL_GetError());
                return;
            }

            remainingFrames -= framesToGenerate;
        }
    }
}

AudioOutput::AudioOutput() :
    sid(nullptr),
    stream(nullptr)
{

}

AudioOutput::~AudioOutput()
{
    stopAudio();
}

AudioOutput::AudioLockGuard::AudioLockGuard(AudioOutput& instance) :
    audioOutput(instance),
    locked(audioOutput.lockAudio())
{

}

AudioOutput::AudioLockGuard::~AudioLockGuard()
{
    if (locked)
        audioOutput.unlockAudio();
}

bool AudioOutput::playAudio()
{
    if (stream)
        return true;

    SDL_AudioSpec spec{};
    spec.freq = SAMPLE_RATE;
    spec.format = SDL_AUDIO_S16;
    spec.channels = CHANNELS;

    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audioCallback, this);

    if (!stream)
    {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't open audio: %s", SDL_GetError());
        return false;
    }

    return true;
}

void AudioOutput::pauseAudio()
{
    if (stream)
    {
        if (!SDL_PauseAudioStreamDevice(stream))
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't pause audio: %s", SDL_GetError());
    }
}

void AudioOutput::stopAudio()
{
    if (stream)
    {
        SDL_PauseAudioStreamDevice(stream);

        SDL_SetAudioStreamGetCallback(stream, nullptr, nullptr);

        sid = nullptr;

        SDL_DestroyAudioStream(stream);
        stream = nullptr;
    }
    else
    {
        sid = nullptr;
    }
}

void AudioOutput::resumeAudio()
{
    if (stream)
    {
        if (!SDL_ResumeAudioStreamDevice(stream))
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't resume audio: %s", SDL_GetError());
    }
}

bool AudioOutput::lockAudio()
{
    if (!stream)
        return true;

    return SDL_LockAudioStream(stream);
}

void AudioOutput::unlockAudio()
{
    if (stream)
    {
        if (!SDL_UnlockAudioStream(stream))
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't unlock audio stream: %s", SDL_GetError());
    }
}

void AudioOutput::clearQueuedAudio()
{
    if (stream)
    {
        if (!SDL_ClearAudioStream(stream))
            SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "Couldn't clear audio stream: %s", SDL_GetError());
    }
}

void AudioOutput::fillAudioBuffer(Uint8* outputBuffer, int len)
{
    if (!outputBuffer || len <= 0)
        return;

    Sint16* buffer = reinterpret_cast<Sint16*>(outputBuffer);
    const int numSamplesPerChannel = len / (sizeof(Sint16) * CHANNELS);

    for (int i = 0; i < numSamplesPerChannel; ++i)
    {
        SIDManager::StereoSample stereoSample{};

        if (sid)
            stereoSample = sid->popStereoSample();

        const auto leftSample = static_cast<Sint16>(stereoSample.left * 32767.0);
        const auto rightSample = static_cast<Sint16>(stereoSample.right * 32767.0);

        buffer[i * CHANNELS + 0] = leftSample;
        buffer[i * CHANNELS + 1] = rightSample;
    }
}
