// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef RESETCONTROLLER_H
#define RESETCONTROLLER_H

#include <string>
#include "CPUTiming.h"
#include "Common/MediaError.h"
#include "Common/SIDModel.h"

// forward declares
class AudioOutput;
class Bus;
class Cartridge;
class CIA1;
class CIA2;
class CPU;
class CPU6510Port;
class DataBusLatch;
class IEEE488Bus;
class IECBus;
class InputManager;
class MediaManager;
class Memory;
class PLA;
class REU;
class SIDManager;
class UserPort;
class Vic;

enum class VideoMode;

class ResetController
{
public:
    ResetController(
        AudioOutput& audioOutput,
        Bus& bus,
        CPU& cpu,
        CPU6510Port& cpu6510Port,
        DataBusLatch& dataBusLatch,
        IEEE488Bus& ieee488Bus,
        Memory& mem,
        PLA& pla,
        REU& reu,
        CIA1& cia1,
        CIA2& cia2,
        Vic& vic,
        SIDManager& sid,
        IECBus& iecBus,
        InputManager& inputMgr,
        Cartridge& cart,
        UserPort& userPort,
        MediaManager* media,
        const std::string& basicRom,
        const std::string& kernalRom,
        const std::string& charRom,
        VideoMode& videoMode,
        SIDModel& sidModel,
        const CPUConfig*& cpuCfg);

    ~ResetController() = default;

    MediaLoadResult warmReset();
    MediaLoadResult coldReset();
    void setVideoMode(const std::string& mode);
    void setSIDModel(const std::string& model);

private:
    AudioOutput& audioOutput_;
    Bus& bus_;
    CPU& cpu_;
    CPU6510Port& cpu6510Port_;
    DataBusLatch& dataBusLatch_;
    IEEE488Bus& ieee488Bus_;
    Memory& mem_;
    PLA& pla_;
    REU& reu_;
    CIA1& cia1_;
    CIA2& cia2_;
    Vic& vic_;
    SIDManager& sid_;
    IECBus& iecBus_;
    InputManager& inputMgr_;
    Cartridge& cart_;
    UserPort& userPort_;
    MediaManager* media_;

    const std::string& basicRom_;
    const std::string& kernalRom_;
    const std::string& charRom_;

    VideoMode& videoMode_;
    SIDModel& sidModel_;
    const CPUConfig*& cpuCfg_;
};

#endif // RESETCONTROLLER_H
