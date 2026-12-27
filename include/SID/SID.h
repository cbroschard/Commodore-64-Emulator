// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SID_H
#define SID_H

#include <algorithm>
#include <atomic>
#include <array>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <queue>
#include <sstream>
#include "Common/VideoMode.h"
#include "Debug/TraceManager.h"
#include "SID/Filter.h"
#include "SID/RingBuffer.h"
#include "SID/SIDModelProfile.h"
#include "SID/Voice.h"
#include "StateReader.h"
#include "StateWriter.h"

// Forward declarations
class CIA1;
class ControlPort;
class CPU;
class DataBusLatch;
class Vic;

class SID
{
    public:
        explicit SID(double initialSampleRate);
        ~SID();

        inline void attachCIA1Instance(CIA1* instance) { cia1 = instance; }
        inline void attachControlPort1Instance(ControlPort* instance) { controlPort1 = instance; }
        inline void attachControlPort2Instance(ControlPort* instance) { controlPort2 = instance; }
        inline void attachCPUInstance(CPU* instance) { cpu = instance; }
        inline void attachDataBusLatchInstance(DataBusLatch* instance) { dataBus = instance; }
        inline void attachTraceManagerInstance(TraceManager* instance) { traceMgr = instance; }
        inline void attachVICInstance(Vic* instance) { vicII = instance; }

        // State management
        void saveState(StateWriter& wrtr) const;
        bool loadState(StateReader& rdr);

        // Getters
        inline double getSidCyclesPerAudioSample() const { return sidCyclesPerAudioSample; }
        inline double getSIDCycleCounter() const { return sidCycleCounter; }

        inline bool isAudioBufferFull() const { return audioBuf.full(); }
        inline size_t getAudioBufferFreeSpace() const { return audioBuf.freeSpace(); }

        // Setters
        void setMode(VideoMode mode);
        void setSampleRate(double sample);
        void setSIDCycleCounter(double value) { sidCycleCounter = value; }

        // Register read/write
        uint8_t readRegister(uint16_t address);
        uint8_t peekRegister(uint16_t address) const;
        void writeRegister(uint16_t address, uint8_t value);

        double generateAudioSample();

        size_t getPendingAudioSamples(uint32_t cycles) const;

        void tick(uint32_t cycles, bool bufferAudio = true);

        double popSample();
        double popUnderrunSample();

        void clearAudioBuffer();

        // Full reset to default power on state
        void reset();

        // SID Model
        void setSIDModel(SIDModel model);
        inline SIDModel getSIDModel() const { return sidModel_; }

        // ML Monitor access
        inline int getAudioBufferedSamples() const { return static_cast<int>(audioBuf.size()); }
        std::array<uint8_t, 0x20> getRegisterDebugSnapshot() const;
        std::string dumpRegisters(const std::string& group) const;
        std::string dumpAudioStats() const;
        std::string dumpCutoffTable() const;
        void resetAudioStats();

    private:
        SIDModel sidModel_;

        // Non owning pointers
        CIA1* cia1;
        ControlPort* controlPort1;
        ControlPort* controlPort2;
        CPU* cpu;
        DataBusLatch* dataBus;
        TraceManager* traceMgr;
        Vic* vicII;

        uint8_t sidBusLatch;
        uint32_t sidBusDecayCycles;

        // Potentiometer conversion state
        static constexpr uint32_t POT_CONVERSION_CYCLES = 512;

        uint8_t potXValue;
        uint8_t potYValue;
        uint32_t potCycleCounter;

        // buffer
        RingBuffer<8192> audioBuf;

        VideoMode mode_;

        double hpPrevIn;
        double hpPrevOut;
        static constexpr double HP_ALPHA = 0.9997;

        double lastOutputSample;
        double underrunOutputSample;
        double recoveryStartSample;

        bool audioWasUnderrunning;
        int underrunRecoverySamples;

        // Frequency and sample rate
        double sampleRate;
        double sidClockFrequency;
        double sidCyclesPerAudioSample;

        double sidCycleCounter;

        std::atomic<uint64_t> audioGeneratedSamples {0};
        std::atomic<uint64_t> audioConsumedSamples  {0};
        std::atomic<uint64_t> audioUnderrunCount    {0};

        // Synthesis components:
        Voice voice1;
        Voice voice2;
        Voice voice3;
        Filter filterobj;

        // Voice structure
        struct voiceRegisters
        {
            uint8_t frequencyLow;
            uint8_t frequencyHigh;
            uint8_t pulseWidthLow;
            uint8_t pulseWidthHigh;
            uint8_t control;
            uint8_t attackDecay;
            uint8_t sustainRelease;
        };

        // Filter structure
        struct filterRegister
        {
            uint8_t cutoffLow;
            uint8_t cutoffHigh;
            uint8_t resonanceControl;
            uint8_t volume;
        };

        // Registers structure
        struct SIDRegisters
        {
            voiceRegisters voice1;
            voiceRegisters voice2;
            voiceRegisters voice3;
            filterRegister filter;
        } sidRegisters;

        // Helpers
        inline void refreshDataBusDecay() { sidBusDecayCycles = sidDataBusDecayCycles(sidModel_); }
        static uint16_t combineBytes(uint8_t high, uint8_t low);
        static void updateEnvelopeParameters(Voice& voice, const voiceRegisters& regs);
        void updateCutoffFromRegisters();
        static void applyVoiceControl(Voice& voice, uint8_t oldControl, uint8_t newControl);
        void configureOscillatorSources();
        double handleAudioUnderrun();

        // Potentiometer conversion
        void updatePotentiometers(uint32_t cycles);

        uint8_t readPotX() const;
        uint8_t readPotY() const;

        const ControlPort* getSelectedControlPort() const;

        // Monitor helpers
        static std::string decodeControlRegister(uint8_t control);
        static std::string decodeADSR(const voiceRegisters& regs, const Voice& voice);
        std::string dumpVoice(const voiceRegisters& regs, const Voice& voice, int index) const;
};
#endif // SID_H
