// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iostream>
#include "AudioOutput.h"
#include "Bus.h"
#include "Cartridge.h"
#include "CIA1.h"
#include "CIA2.h"
#include "CPU.h"
#include "CPU6510Port.h"
#include "DataBusLatch.h"
#include "Drive/Drive.h"
#include "IEC/IECBus.h"
#include "IEEE488/IEEE488Bus.h"
#include "Input/InputManager.h"
#include "MediaManager.h"
#include "Memory.h"
#include "PLA.h"
#include "REU.h"
#include "ResetController.h"
#include "SID/SIDManager.h"
#include "UserPort/UserPort.h"
#include "Vic.h"

ResetController::ResetController(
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
    const CPUConfig*& cpuCfg)
    : audioOutput_(audioOutput)
    , bus_(bus)
    , cpu_(cpu)
    , cpu6510Port_(cpu6510Port)
    , dataBusLatch_(dataBusLatch)
    , ieee488Bus_(ieee488Bus)
    , mem_(mem)
    , pla_(pla)
    , reu_(reu)
    , cia1_(cia1)
    , cia2_(cia2)
    , vic_(vic)
    , sid_(sid)
    , iecBus_(iecBus)
    , inputMgr_(inputMgr)
    , cart_(cart)
    , userPort_(userPort)
    , media_(media)
    , basicRom_(basicRom)
    , kernalRom_(kernalRom)
    , charRom_(charRom)
    , videoMode_(videoMode)
    , sidModel_(sidModel)
    , cpuCfg_(cpuCfg)
{
}

void ResetController::setVideoMode(const std::string& mode)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput_);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return;
    }

    if (mode == "PAL" || mode == "pal")
    {
        videoMode_ = VideoMode::PAL;
        cpuCfg_ = &PAL_CPU;
    }
    else
    {
        videoMode_ = VideoMode::NTSC;
        cpuCfg_ = &NTSC_CPU;
    }

    cpu_.setMode(videoMode_);
    vic_.setMode(videoMode_);
    sid_.setMode(videoMode_);
    cia1_.setMode(videoMode_);
    cia2_.setMode(videoMode_);
    if (media_) media_->setVideoMode(videoMode_);

    sid_.clearAudioBuffers();
    sid_.synchronizeAudioTiming();
    audioOutput_.clearQueuedAudio();
}

void ResetController::setSIDModel(const std::string& model)
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput_);

    if (!audioGuard.isLocked())
    {
        std::cerr << "Unable to lock audio stream!" << std::endl;
        return;
    }

    if (model == "8580" || model == "MOS8580")
        sidModel_ = SIDModel::MOS8580;
    else
        sidModel_ = SIDModel::MOS6581;

    sid_.setSIDModel(0, sidModel_);

    sid_.clearAudioBuffers();
    audioOutput_.clearQueuedAudio();
}

MediaLoadResult ResetController::warmReset()
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput_);

    if (!audioGuard.isLocked())
    {
        std::cerr << "[ResetController] Warm reset aborted: "
                  << "Unable to lock audio stream!\n";

        return MediaLoadResult::fail(
            "Unable to lock audio stream."
        );
    }

    // Stop the tape if playing
    if (media_)
        media_->tapeStop();

    const bool cartAttachedNow =
        (media_ && media_->getState().cartAttached);

    if (cartAttachedNow)
    {
        bus_.setCartridgeAttached(true);
        pla_.setCartridgeAttached(true);

        cart_.reset();
    }
    else
    {
        bus_.setCartridgeAttached(false);
        pla_.setCartridgeAttached(false);

        cart_.setGameLine(true);
        cart_.setExROMLine(true);
    }

    // Reset the CPU port and synchronize the PLA memory configuration.
    cpu6510Port_.reset();

    iecBus_.reset();
    vic_.reset();
    cia1_.reset();
    cia2_.reset();
    dataBusLatch_.reset();
    reu_.reset();
    userPort_.reset();
    sid_.reset();
    inputMgr_.resetInputState();

    cpu_.reset();

    cpu_.setRDY(vic_.getBA());
    cpu_.setAEC(vic_.getAEC());

    audioOutput_.clearQueuedAudio();

    return MediaLoadResult::ok();
}

MediaLoadResult ResetController::coldReset()
{
    AudioOutput::AudioLockGuard audioGuard(audioOutput_);

    if (!audioGuard.isLocked())
    {
        std::cerr << "[ResetController] Cold reset aborted: "
                  << "Unable to lock audio stream!\n";

        return MediaLoadResult::fail(
            "Unable to lock audio stream."
        );
    }

    // Preserve pending disk writes before resetting hardware.
    if (media_)
    {
        const MediaLoadResult result = media_->flushAndSaveMedia();

        if (!result.success)
        {
            std::cerr
                << "[ResetController] Cold reset aborted: "
                << result.error << '\n';

            return result;
        }

        media_->tapeStop();
    }

    const bool cartAttachedNow =
        (media_ && media_->getState().cartAttached);

    if (!mem_.Initialize(basicRom_, kernalRom_, charRom_))
        throw std::runtime_error(
            "Error: Problem encountered initializing memory!"
        );

    pla_.reset();

    if (cartAttachedNow)
    {
        bus_.setCartridgeAttached(true);
        pla_.setCartridgeAttached(true);

        // Memory initialization cleared cartridge mappings.
        // Reset the mapper and restore its initial mapping.
        cart_.reset();
    }
    else
    {
        bus_.setCartridgeAttached(false);
        pla_.setCartridgeAttached(false);

        cart_.setGameLine(true);
        cart_.setExROMLine(true);
    }

    // Reset the CPU port and synchronize the PLA memory configuration.
    cpu6510Port_.reset();

    // Reset attached IEC disk drives during a cold reset.
    // Prevent previously uploaded fastloader code from
    // continuing to execute after the host has reset.
    for (const auto& [deviceNumber, peripheral] :
         iecBus_.getRegisteredPeripherals())
    {
        if (peripheral)
        {
            if (Drive* drive = peripheral->asDrive())
                drive->reset();
        }
    }

    iecBus_.reset();

    // Clear IEEE-488 bus signals and pending transitions.
    ieee488Bus_.reset();

    // Reset attached IEEE-488 disk drives.
    for (const auto& registration :
         ieee488Bus_.getRegisteredDrives())
    {
        if (registration.drive)
            registration.drive->reset();
    }

    // Synchronize bus transitions generated during drive reset.
    ieee488Bus_.dispatchPendingChanges();

    // Restore the cartridge controller's electrical outputs.
    if (cartAttachedNow)
        cart_.reset();

    ieee488Bus_.dispatchPendingChanges();

    vic_.reset();
    cia1_.reset();
    cia2_.reset();
    dataBusLatch_.reset();
    reu_.reset();
    userPort_.reset();
    sid_.reset();
    inputMgr_.resetInputState();

    cpu_.reset();

    cpu_.setRDY(vic_.getBA());
    cpu_.setAEC(vic_.getAEC());

    audioOutput_.clearQueuedAudio();

    return MediaLoadResult::ok();
}
