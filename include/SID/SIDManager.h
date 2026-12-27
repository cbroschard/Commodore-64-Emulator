// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SIDMANAGER_H
#define SIDMANAGER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include "Common/SIDModel.h"
#include "Common/VideoMode.h"
#include "StateReader.h"
#include "StateWriter.h"

// Forward declarations
class CIA1;
class ControlPort;
class CPU;
class DataBusLatch;
class SID;
class TraceManager;
class Vic;

class SIDManager
{
    public:
        SIDManager(double initialSampleRate, VideoMode initialMode);
        ~SIDManager();

        struct SIDConfig
        {
            uint8_t id = 0;
            SIDModel model = SIDModel::MOS6581;
            uint16_t baseAddress = 0xD400;
            bool enabled = true;
            uint8_t volume = 100;
            int8_t panning = 0;
            bool muted = false;
        };

        struct StereoSample
        {
            double left = 0.0;
            double right = 0.0;
        };

        void attachCIA1Instance(CIA1* instance);
        void attachControlPort1Instance(ControlPort* port);
        void attachControlPort2Instance(ControlPort* port);
        void attachCPUInstance(CPU* instance);
        void attachDataBusLatchInstance(DataBusLatch* instance);
        void attachTraceManagerInstance(TraceManager* instance);
        void attachVICInstance(Vic* instance);

        void saveState(StateWriter& wrtr) const;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr);

        void reset();

        void tick(uint32_t cycles);

        void clearAudioBuffers();

        void synchronizeAudioTiming();

        // Audio API
        StereoSample popStereoSample();

        // Memory API
        uint8_t readRegister(uint16_t address);
        void writeRegister(uint16_t address, uint8_t value);
        uint8_t peekRegister(uint16_t address) const;

        // Management
        bool addSID(const SIDConfig& config);
        bool removeSID(uint8_t id);

        // Getters
        int getAudioBufferedSamples() const;
        SID* getSID(uint8_t id);
        const SID* getSID(uint8_t id) const;
        SID* getPrimarySID();
        const SID* getPrimarySID() const;
        const SIDConfig* getSIDConfig(uint8_t id) const;
        std::vector<SIDConfig> getSIDConfigs() const;

        inline std::size_t getSIDCount() const { return sidInstances.size(); }

        // Setters
        void setMode(VideoMode newMode);
        void setSampleRate(double newSampleRate);
        bool setSIDModel(uint8_t id, SIDModel model);
        bool setSIDAddress(uint8_t id, uint16_t address);
        bool setSIDEnabled(uint8_t id, bool enabled);
        bool setSIDVolume(uint8_t id, uint8_t volume);
        bool setSIDPanning(uint8_t id, int8_t panning);
        bool setSIDMuted(uint8_t id, bool muted);

        // Helpers
        bool handlesAddress(uint16_t address) const;
        bool isAudioTimingSynchronized() const;

    private:
        // Non owning pointers
        CIA1* cia1;
        ControlPort* controlPort1;
        ControlPort* controlPort2;
        CPU* cpu;
        DataBusLatch* dataBus;
        TraceManager* traceMgr;
        Vic* vicII;

        struct SIDInstance
        {
            SIDConfig config;
            std::unique_ptr<SID> chip;
        };

        std::vector<SIDInstance> sidInstances;

        static constexpr uint8_t MAX_SID_COUNT = 8;
        static constexpr uint8_t PRIMARY_SID_ID = 0;
        static constexpr uint16_t PRIMARY_SID_ADDRESS = 0xD400;

        static constexpr uint16_t SID_REGISTER_COUNT = 32;

        // Standard SID address space
        static constexpr uint16_t SID_MIRROR_START = 0xD400;
        static constexpr uint16_t SID_MIRROR_END   = 0xD7FF;

        // Expansion I/O 1
        static constexpr uint16_t SID_IO1_START = 0xDE00;
        static constexpr uint16_t SID_IO1_END   = 0xDEFF;

        // Expansion I/O 2
        static constexpr uint16_t SID_IO2_START = 0xDF00;
        static constexpr uint16_t SID_IO2_END   = 0xDFFF;

        double sampleRate;
        VideoMode mode;

        // Helpers
        uint16_t normalizeAddress(uint16_t address) const;
        const SIDInstance* resolveSID(uint16_t address) const;
        bool isValidAddress(uint16_t address) const;
        bool isAddressAvailable(uint16_t address) const;
        SIDInstance* findSIDInstance(uint8_t id);
        const SIDInstance* findSIDInstance(uint8_t id) const;
        bool canBufferAudioFrame(uint32_t cycles) const;
};

#endif // SIDMANAGER_H
