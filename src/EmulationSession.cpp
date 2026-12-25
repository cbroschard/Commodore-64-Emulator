// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <exception>
#include <stdexcept>
#include <thread>
#include "Computer.h"
#include "CPUTiming.h"
#include "DebugManager.h"
#include "EmulationSession.h"
#include "Common/ErrorReporter.h"
#include "IEEE488/IEEE488Bus.h"
#include "MachineComponents.h"
#include "MachineRomConfig.h"
#include "MachineRunTimeState.h"
#include "MonitorController.h"
#include "SID/SIDController.h"
#include "UIBridge.h"

EmulationSession::EmulationSession(Computer& host, MachineComponents& components,
                                   MachineRuntimeState& runtime,
                                   MachineRomConfig& roms,
                                   std::atomic<bool>& uiQuit)
    : host_(host),
      components_(components),
      runtime_(runtime),
      roms_(roms),
      uiQuit_(uiQuit),
      audioOutput_(*components.audioOutput),
      cart_(*components.cart),
      cia1_(*components.cia1),
      cia2_(*components.cia2),
      cpu_(*components.cpu),
      dataBus_(*components.dataBus),
      debug_(*components.debug),
      ui_(*components.ui),
      iecBus_(*components.iecBus),
      inputMgr_(*components.inputMgr),
      inputRouter_(*components.inputRouter),
      media_(*components.media),
      mem_(*components.mem),
      pla_(*components.pla),
      sid_(*components.sid),
      sidController_(*components.sidController),
      uiBridge_(*components.uiBridge),
      vic_(*components.vic),
      videoOutput_(*components.videoOutput),
      frameDuration_(0.0),
      nextFrameTime_(),
      lastVideoMode_(runtime.videoMode),
      lastCpuCfg_(runtime.cpuCfg),
      audioPausedForMonitor_(false),
      audioStarted_(false),
      audioCatchupMode_(true),
      executedFrameCycles_(0),
      executedVideoFrames_(0),
      frameExecutionMs_(0.0),
      frameMeasurementValid_(false)
{

}

EmulationSession::~EmulationSession() = default;

bool EmulationSession::run()
{
    try
    {
        if (!initializeMachine())
        {
            shutdown();
            return false;
        }

        runtime_.performance.reset();

        while (runtime_.running)
        {
            const auto frameStart = std::chrono::steady_clock::now();

            processEvents();

            // Quit events must stop execution immediately.
            if (!runtime_.running)
                break;

            if (!runFrame())
                break;

            if (!runtime_.running)
                break;

            if (!finalizeFrame())
                break;

            const auto frameEnd = std::chrono::steady_clock::now();

            if (frameMeasurementValid_ && !runtime_.uiPaused.load())
            {
                auto& stats = runtime_.performance;

                const double activeMs = std::chrono::duration<double, std::milli>(frameEnd - frameStart).count();

                stats.frames += executedVideoFrames_;
                stats.cycles += executedFrameCycles_;
                stats.totalExecutionMs += frameExecutionMs_;
                stats.maxExecutionMs = std::max(stats.maxExecutionMs, frameExecutionMs_);
                stats.totalActiveMs += activeMs;
                stats.maxActiveFrameMs = std::max(stats.maxActiveFrameMs, activeMs);
            }
        }
    }
    catch (...)
    {
        // Attempt cleanup without masking the original exception.
        try
        {
            shutdown();
        }
        catch (...)
        {
            std::cerr
                << "[EmulationSession] Cleanup failed "
                << "following an exception.\n";
        }

        // Allow main.cpp to display the fatal error dialog.
        throw;
    }

    shutdown();

    return true;
}

bool EmulationSession::initializeMachine()
{
     // Connect the main SDL window to the input router.
    inputRouter_.attachWindowInstance(videoOutput_.getWindow());

    inputRouter_.setLightPenCoordinateCallback(
        [this](float windowX, float windowY,
               uint16_t& rasterX, uint16_t& rasterY) -> bool
        {
            int framebufferX = 0;
            int framebufferY = 0;

            if (ui_.isFileDialogOpen() || ImGui::GetIO().WantCaptureMouse)
                return false;

            if (!videoOutput_.windowToFramebuffer(windowX, windowY, framebufferX, framebufferY))
                return false;

            return vic_.framebufferToRaster(
                framebufferX, framebufferY, rasterX, rasterY);
        }
    );

    if (!mem_.Initialize(roms_.basicROM, roms_.kernalROM, roms_.charROM))
        throw std::runtime_error("Unable to initialize C64 memory:\n\n" + mem_.getLastError());

    iecBus_.reset();
    pla_.reset();
    cpu_.reset();
    dataBus_.reset();
    vic_.reset();
    cia1_.reset();
    cia2_.reset();
    sid_.reset();

    cpu_.setMode(runtime_.videoMode);
    vic_.setMode(runtime_.videoMode);
    sid_.setMode(runtime_.videoMode);
    cia1_.setMode(runtime_.videoMode);
    cia2_.setMode(runtime_.videoMode);
    videoOutput_.setMode(runtime_.videoMode);
    media_.setVideoMode(runtime_.videoMode);

    iecBus_.setHostCpuHz(runtime_.cpuCfg->clockSpeedHz);
    iecBus_.setRomControlledIEC(true);

    if (components_.ieee488Bus)
        components_.ieee488Bus->setHostCpuHz(runtime_.cpuCfg->clockSpeedHz);

    sid_.setSampleRate(audioOutput_.getSampleRate());

    // Process boot attachments.
    if (const auto error = media_.applyBootAttachments())
        ui_.showMediaLoadError(*error);

    audioOutput_.playAudio();
    sid_.setSampleRate(audioOutput_.getSampleRate());

    audioStarted_ = false;
    audioCatchupMode_ = true;

    // Show the ImGui menu
    videoOutput_.setGuiCallback([this]()
    {
        ui_.draw(videoOutput_.getRenderer());
    });

    // Prime the renderer once up front
    videoOutput_.finishFrameAndSignal();
    videoOutput_.renderFrame(runtime_.running);

    frameDuration_ = std::chrono::duration<double, std::milli>(1000.0 / runtime_.cpuCfg->frameRate);
    nextFrameTime_ = std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(frameDuration_);

    return true;
}

void EmulationSession::processEvents()
{
    const bool monitorOpen = debug_.monitorController().isOpen();

    // Release mouse capture whenever host UI requires input.
    if (monitorOpen || ui_.isFileDialogOpen())
        inputRouter_.setMouseCaptured(false);

    // Validate current mouse capture state.
    inputRouter_.updateMouseCapture();

    if (monitorOpen && !audioPausedForMonitor_)
    {
        audioOutput_.pauseAudio();
        audioPausedForMonitor_ = true;
    }
    else if (!monitorOpen && audioPausedForMonitor_)
    {
        audioOutput_.resumeAudio();
        audioPausedForMonitor_ = false;
    }

    SDL_Event e;

    while (SDL_PollEvent(&e))
    {
        const bool mouseEvent =
            e.type == SDL_EVENT_MOUSE_MOTION ||
            e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
            e.type == SDL_EVENT_MOUSE_WHEEL;

        // Captured mouse events belong to the C64,
        // not the emulator's ImGui interface.
        if (mouseEvent && inputRouter_.isMouseCaptured())
        {
            inputRouter_.handleEvent(e);
            continue;
        }

        // Normal SDL window and ImGui event processing.
        videoOutput_.handleEvent(e);

        if (inputRouter_.handleEvent(e))
            continue;

        if (e.type == SDL_EVENT_QUIT)
            uiQuit_ = true;
    }

    debug_.tick();

    // Recheck in case the monitor opened during event handling.
    const bool monitorNowOpen = debug_.monitorController().isOpen();

    if (monitorNowOpen || ui_.isFileDialogOpen())
        inputRouter_.setMouseCaptured(false);

    inputRouter_.updateMouseCapture();

    if (!monitorNowOpen && !ui_.isFileDialogOpen())
        inputMgr_.tick();
}

bool EmulationSession::runFrame()
{
    executedFrameCycles_ = 0;
    executedVideoFrames_ = 0;
    frameExecutionMs_ = 0.0;
    frameMeasurementValid_ = false;

    syncTimingFromRuntimeMode();

    const bool monitorOpen = debug_.monitorController().isOpen();

    const bool paused = runtime_.uiPaused.load() || monitorOpen || ui_.isFileDialogOpen();

    if (paused)
        return true;

    const auto executionStart = std::chrono::steady_clock::now();

    if (runtime_.pendingBusPrime)
    {
        iecBus_.reset();

        runtime_.pendingBusPrime = false;
        runtime_.busPrimedAfterBoot = true;
    }

    int frameCycles = 0;
    const int targetCycles = runtime_.cpuCfg->cyclesPerFrame();

    while (frameCycles < targetCycles || (cpu_.getUseMicroOps() && !cpu_.isAtInstructionBoundary()))
    {
        try
        {
            if (cpu_.isAtInstructionBoundary())
            {
                const uint16_t pc = cpu_.getPC();

                if (!runtime_.uiPaused.load() && debug_.hasBreakpoint(pc))
                {
                    debug_.onBreakpoint(pc);
                    break;
                }
            }

            host_.tickCycle();

        }
        catch (const std::exception& e)
        {
            throw std::runtime_error(std::string("Emulation execution failed:\n\n") + e.what());
        }
        catch (...)
        {
            throw std::runtime_error("An unknown exception occurred during emulation.");
        }

        if (vic_.isFrameDone())
        {
            vic_.clearFrameFlag();
            videoOutput_.finishFrameAndSignal();

            ++executedVideoFrames_;
        }

        ++frameCycles;

        if (runtime_.uiPaused.load())
            break;

        if (frameCycles > targetCycles + 32)
            break;
    }

    const auto executionEnd = std::chrono::steady_clock::now();

    executedFrameCycles_ = frameCycles;
    frameExecutionMs_ = std::chrono::duration<double, std::milli>(executionEnd - executionStart).count();
    frameMeasurementValid_ = frameCycles >= targetCycles && !runtime_.uiPaused.load();

    return true;
}

bool EmulationSession::finalizeFrame()
{
    if (uiQuit_.exchange(false))
    {
        if (uiBridge_.requestQuit())
            return false;
    }

    // Process UI commands before frame pacing is calculated.
    // This lets PAL/NTSC changes update runtime_.cpuCfg/frameDuration_
    // before we compute frameStep below.
    uiBridge_.processCommands();

    if (!runtime_.running)
        return false;

    // Only advance deferred media loading when emulation
    // has actually executed and is not paused.
    if (frameMeasurementValid_ && !runtime_.uiPaused.load() && !debug_.monitorController().isOpen() && !ui_.isFileDialogOpen())
    {
        if (const auto error = media_.tick())
            ui_.showMediaLoadError(*error);
    }

    // UI commands may have changed control port attachments.
    inputRouter_.updateMouseCapture();

    syncTimingFromRuntimeMode();

    if (!sidController_.recoverAudioSynchronization())
        throw std::runtime_error("Unable to recover SID audio synchronization.");

    ui_.setMediaViewState(uiBridge_.buildMediaViewState());

    auto now = std::chrono::steady_clock::now();
    const auto frameStep = std::chrono::duration_cast<std::chrono::steady_clock::duration>(frameDuration_);

    const int blockSamples = std::max(1, audioOutput_.getBlockSamples());

    // Hysteresis thresholds.
    // Start/resume with 2 SDL blocks of cushion.
    // If we fall below 1/2 block, catch up until we rebuild to 2 blocks.
    const int highWatermark = blockSamples * 3;
    const int lowWatermark  = blockSamples;

    const int audioBuffered = sid_.getAudioBufferedSamples();

    // Initial startup: do not start SDL until SID has built a real cushion.
    if (!audioStarted_)
    {
        audioCatchupMode_ = true;

        if (audioBuffered >= highWatermark)
        {
            audioOutput_.resumeAudio();
            audioStarted_ = true;
            audioCatchupMode_ = false;
        }
    }
    else
    {
        // Runtime catch-up hysteresis.
        if (audioBuffered < lowWatermark)
        {
            audioCatchupMode_ = true;
        }
        else if (audioBuffered >= highWatermark)
        {
            audioCatchupMode_ = false;
        }
    }

    if (frameMeasurementValid_ && !runtime_.uiPaused.load())
    {
        auto& stats = runtime_.performance;

        stats.minAudioBuffered = std::min(stats.minAudioBuffered, audioBuffered);
        stats.maxAudioBuffered = std::max(stats.maxAudioBuffered, audioBuffered);
        stats.audioBufferTotal += static_cast<uint64_t>(audioBuffered);

        ++stats.audioBufferMeasurements;

        if (audioCatchupMode_)
            stats.catchupFrames += executedVideoFrames_;
    }

    if (now < nextFrameTime_)
    {
        if (!audioCatchupMode_)
            std::this_thread::sleep_until(nextFrameTime_);
        else
        {
            // Do not sleep while building/rebuilding audio cushion.
            nextFrameTime_ = now;
        }
    }

    do
    {
        nextFrameTime_ += frameStep;
    }
    while (nextFrameTime_ <= now);

    videoOutput_.renderFrame(runtime_.running);

    // ImGui may have opened a file dialog during rendering.
    if (ui_.isFileDialogOpen() || debug_.monitorController().isOpen())
        inputRouter_.setMouseCaptured(false);

    return true;
}

void EmulationSession::shutdown()
{
    runtime_.running = false;

    // Release host mouse capture.
    inputRouter_.setMouseCaptured(false);
    inputRouter_.attachWindowInstance(nullptr);

    audioOutput_.stopAudio();

    videoOutput_.setGuiCallback({});

    inputRouter_.setLightPenCoordinateCallback({});

    const MediaLoadResult result = media_.flushAndSaveMedia();

    if (!result.success)
    {
        ErrorReporter::showWarning("Media Save Failure", "The emulator could not save all pending " "media changes during shutdown:\n\n" +
            result.error);
    }
}

void EmulationSession::syncTimingFromRuntimeMode()
{
    if (lastVideoMode_ == runtime_.videoMode &&
        lastCpuCfg_ == runtime_.cpuCfg)
    {
        return;
    }

    lastVideoMode_ = runtime_.videoMode;
    lastCpuCfg_ = runtime_.cpuCfg;

    videoOutput_.setMode(runtime_.videoMode);

    iecBus_.setHostCpuHz(runtime_.cpuCfg->clockSpeedHz);

    if (components_.ieee488Bus)
        components_.ieee488Bus->setHostCpuHz(runtime_.cpuCfg->clockSpeedHz);

    frameDuration_ = std::chrono::duration<double, std::milli>(
        1000.0 / runtime_.cpuCfg->frameRate
    );

    nextFrameTime_ = std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            frameDuration_);

    audioStarted_ = false;
    audioCatchupMode_ = true;
}
