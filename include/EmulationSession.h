// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef EMULATION_SESSION_H
#define EMULATION_SESSION_H

#include <atomic>
#include <chrono>
#include <string>
#include "CPUTiming.h"
#include "Common/VideoMode.h"

class AudioOutput;
class Cartridge;
class CIA1;
class CIA2;
class Computer;
class CPU;
class DataBusLatch;
class DebugManager;
class EmulatorUI;
class IECBus;
class InputManager;
class InputRouter;
class MediaManager;
class Memory;
class PLA;
class SIDController;
class SIDManager;
class UIBridge;
class Vic;
class VideoOutput;

struct MachineComponents;
struct MachineRuntimeState;
struct MachineRomConfig;

class EmulationSession
{
    public:
        EmulationSession(Computer& host, MachineComponents& components, MachineRuntimeState& runtime,
                         MachineRomConfig& roms, std::atomic<bool>& uiQuit);
        ~EmulationSession();

        bool run();

    private:
        bool initializeMachine();
        void processEvents();
        bool runFrame();
        bool finalizeFrame();
        void shutdown();

    private:
        Computer& host_;
        MachineComponents& components_;
        MachineRuntimeState& runtime_;
        MachineRomConfig& roms_;
        std::atomic<bool>& uiQuit_;

        // Cached hot references for debug-build performance
        AudioOutput& audioOutput_;
        Cartridge& cart_;
        CIA1& cia1_;
        CIA2& cia2_;
        CPU& cpu_;
        DataBusLatch& dataBus_;
        DebugManager& debug_;
        EmulatorUI& ui_;
        IECBus& iecBus_;
        InputManager& inputMgr_;
        InputRouter& inputRouter_;
        MediaManager& media_;
        Memory& mem_;
        PLA& pla_;
        SIDManager& sid_;
        SIDController& sidController_;
        UIBridge& uiBridge_;
        Vic& vic_;
        VideoOutput& videoOutput_;

        std::chrono::duration<double, std::milli> frameDuration_;
        std::chrono::steady_clock::time_point nextFrameTime_;

        VideoMode lastVideoMode_;
        const CPUConfig* lastCpuCfg_;

        bool audioPausedForMonitor_;
        bool audioStarted_;
        bool audioCatchupMode_;
        int executedFrameCycles_;
        int executedVideoFrames_;
        double frameExecutionMs_;
        bool frameMeasurementValid_;

        void syncTimingFromRuntimeMode();
};

#endif // EMULATION_SESSION_H
