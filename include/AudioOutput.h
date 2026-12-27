// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef AUDIOOUTPUT_H
#define AUDIOOUTPUT_H

#include <SDL3/SDL.h>

class SIDManager;

class AudioOutput
{
    public:
        AudioOutput();
        ~AudioOutput();

        class AudioLockGuard
        {
            public:
                AudioLockGuard(AudioOutput& audioOutput);
                ~AudioLockGuard();

                AudioLockGuard(const AudioLockGuard&) = delete;
                AudioLockGuard& operator=(const AudioLockGuard&) = delete;

                AudioLockGuard(AudioLockGuard&&) = delete;
                AudioLockGuard& operator=(AudioLockGuard&&) = delete;

                inline bool isLocked() const { return locked; }

            private:
                AudioOutput& audioOutput;
                bool locked;
        };

        AudioOutput(const AudioOutput&) = delete;
        AudioOutput& operator=(const AudioOutput&) = delete;

        AudioOutput(AudioOutput&&) = delete;
        AudioOutput& operator=(AudioOutput&&) = delete;

        inline void attachSIDInstance(SIDManager* instance) { sid = instance; }

        bool playAudio();
        void pauseAudio();
        void stopAudio();
        void resumeAudio();

        bool lockAudio();
        void unlockAudio();

        void clearQueuedAudio();

        void fillAudioBuffer(Uint8* buffer, int len);

        inline int getBlockSamples() const { return BUFFER_SIZE; }
        inline int getSampleRate() const { return SAMPLE_RATE; }
        inline bool isPaused() const { return stream && SDL_AudioStreamDevicePaused(stream); }

    protected:

    private:
        // Non-owning pointer
        SIDManager* sid;

        // SDL-owned audio stream handle
        SDL_AudioStream* stream;

        static constexpr int SAMPLE_RATE = 44100;
        static constexpr int CHANNELS = 2;
        static constexpr int BUFFER_SIZE = 2048;
};

#endif // AUDIOOUTPUT_H
