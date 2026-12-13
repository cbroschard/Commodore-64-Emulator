// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PERFORMANCE_STATS_H
#define PERFORMANCE_STATS_H

#include <cstdint>
#include <limits>

struct PerformanceStats
{
    uint64_t frames = 0;
    uint64_t cycles = 0;

    double totalExecutionMs = 0.0;
    double maxExecutionMs = 0.0;

    double totalActiveMs = 0.0;
    double maxActiveFrameMs = 0.0;

    uint64_t catchupFrames = 0;

    int minAudioBuffered = std::numeric_limits<int>::max();
    int maxAudioBuffered = 0;

    uint64_t audioBufferTotal = 0;
    uint64_t audioBufferMeasurements = 0;

    void reset()
    {
        *this = PerformanceStats{};
    }

    double getAverageExecutionMs() const
    {
        return frames > 0 ? totalExecutionMs / frames : 0.0;
    }

    double getFPS() const
    {
        return totalActiveMs > 0.0 ? frames * 1000.0 / totalActiveMs : 0.0;
    }

    double getCyclesPerSecond() const
    {
        return totalActiveMs > 0.0 ? cycles * 1000.0 / totalActiveMs : 0.0;
    }

    double getCatchupPercentage() const
    {
        return frames > 0 ? catchupFrames * 100.0 / frames : 0.0;
    }

    double getAverageAudioBuffered() const
    {
        return audioBufferMeasurements > 0 ? static_cast<double>(audioBufferTotal) / audioBufferMeasurements : 0.0;
    }

    int getMinAudioBuffered() const
    {
        return audioBufferMeasurements > 0 ? minAudioBuffered : 0;
    }
};

#endif // PERFORMANCE_STATS_H
