// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PERFORMANCE_PROFILER_H
#define PERFORMANCE_PROFILER_H

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

enum class ProfileComponent
{
    VICBegin,
    VICPhi1,
    VICPhi2,
    VICEnd,
    CPU,
    SID,
    CIA1,
    CIA2,
    IECBus,
    IEEE488Bus,
    Cartridge,
    LightPen,
    SerialDevices,
    VICFrameInit,
    VICSlotInitial,
    VICDecisionPhase,
    VICSlotRefresh,
    VICBusArbitration,
    Count
};

struct ComponentProfileStats
{
    uint64_t samples = 0;
    double totalNanoseconds = 0.0;
    double maxNanoseconds = 0.0;

    double getAverageNanoseconds() const
    {
        return samples > 0 ? totalNanoseconds / samples : 0.0;
    }
};

class PerformanceProfiler
{
    public:
        using Clock = std::chrono::steady_clock;

        static constexpr uint32_t SAMPLE_INTERVAL = 257;

        void start()
        {
            enabled_ = true;
            cycleCounter_ = 0;
        }

        void stop()
        {
            enabled_ = false;
        }

        bool isEnabled() const
        {
            return enabled_;
        }

        void reset()
        {
            stats_ = {};
            cycleCounter_ = 0;
            sampledCycles_ = 0;
        }

        bool shouldSample()
        {
            if (!enabled_)
                return false;

            if (++cycleCounter_ < SAMPLE_INTERVAL)
                return false;

            cycleCounter_ = 0;
            ++sampledCycles_;

            return true;
        }

        uint64_t getSampledCycles() const
        {
            return sampledCycles_;
        }

        void record(ProfileComponent component, Clock::duration elapsed)
        {
            const auto index = static_cast<std::size_t>(component);
            auto& stats = stats_[index];

            const double ns = std::chrono::duration<double, std::nano>(elapsed).count();

            ++stats.samples;
            stats.totalNanoseconds += ns;

            if (ns > stats.maxNanoseconds)
                stats.maxNanoseconds = ns;
        }

        const ComponentProfileStats& getStats(ProfileComponent component) const
        {
            return stats_[static_cast<std::size_t>(component)];
        }

    private:
        bool enabled_ = false;

        uint32_t cycleCounter_ = 0;
        uint64_t sampledCycles_ = 0;

        std::array<ComponentProfileStats,
            static_cast<std::size_t>(ProfileComponent::Count)> stats_{};
};

#endif // PERFORMANCE_PROFILER_H
