// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#include "Computer.h"
#include "DebugManager.h"
#include "Drive/D1541.h"
#include "Drive/D1571.h"
#include "Drive/D1581.h"
#include "Drive/Drive.h"
#include "EmulationSession.h"
#include "MachineBuilder.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"
#include "ResetController.h"
#include "SID/SIDConfiguration.h"
#include "StateManager.h"
#include "Tape/TapeImageFactory.h"
#include "UIBridge.h"

Computer::Computer(const std::string& imguiConfigPath) :
    videoMode_(VideoMode::NTSC),
    cpuCfg_(&NTSC_CPU),
    running(true),
    uiQuit(false),
    uiPaused(false),
    pendingBusPrime(false),
    busPrimedAfterBoot(false),
    runtime_
    {
        running,
        uiPaused,
        videoMode_,
        sidModel_,
        cpuCfg_,
        pendingBusPrime,
        busPrimedAfterBoot
    },
    cartridgeNMIPending(false),
    swiftLinkBaseAddress(0xDE00),
    turbo232BaseAddress(0xDE00),
    resumeAfterVicCycleBreakpoint(false)
{
    components_.sdlContext = std::make_unique<SDLContext>();
    components_.audioOutput = std::make_unique<AudioOutput>();
    components_.videoOutput = std::make_unique<VideoOutput>(imguiConfigPath);
    components_.bus = std::make_unique<Bus>();
    components_.cart = std::make_unique<Cartridge>();
    components_.cass = std::make_unique<Cassette>();
    components_.cia1 = std::make_unique<CIA1>();
    components_.cia2 = std::make_unique<CIA2>();
    components_.cpu = std::make_unique<CPU>();
    components_.cpu6510Port = std::make_unique<CPU6510Port>();
    components_.dataBus = std::make_unique<DataBusLatch>();
    components_.ui = std::make_unique<EmulatorUI>();
    components_.executionHistory = std::make_unique<ExecutionHistory>(4096);
    components_.expansionManager = std::make_unique<ExpansionManager>(*this);
    components_.iecBus = std::make_unique<IECBus>();
    components_.ieee488Bus = std::make_unique<IEEE488Bus>();
    components_.inputMgr = std::make_unique<InputManager>();
    components_.irq = std::make_unique<IRQLine>();
    components_.keyb = std::make_unique<Keyboard>();
    components_.mem = std::make_unique<Memory>();
    components_.nmiLine = std::make_unique<NMILine>();
    components_.pla = std::make_unique<PLA>();
    components_.reu = std::make_unique<REU>();
    components_.sid = std::make_unique<SIDManager>(44100, videoMode_);
    components_.sidController = std::make_unique<SIDController>(*components_.audioOutput, *components_.sid);
    components_.userPort = std::make_unique<UserPort>();
    components_.rs232Device = std::make_unique<RS232Device>();
    components_.userPortRS232Adapter = std::make_unique<UserPortRS232Adapter>();
    components_.vic = std::make_unique<Vic>();

    // Wire components
    wireUp();
}

Computer::~Computer() noexcept
{
    try
    {
        running = false;

        // Release mouse capture before SDL objects are destroyed.
        if (components_.inputRouter)
        {
            components_.inputRouter->setMouseCaptured(false);
            components_.inputRouter->attachWindowInstance(nullptr);
        }

        detachVirtualModem();
        detachSwiftLinkVirtualModem();
        detachTurbo232VirtualModem();

        if (components_.userPort)
            components_.userPort->detachDevice();

        if (components_.debug)
            components_.debug->closeMonitor();

        if (components_.videoOutput)
        {
            components_.videoOutput->setGuiCallback({});
            components_.videoOutput->setInputCallback({});
            components_.videoOutput->setMonitorOpenCallback({});
        }

        if (components_.audioOutput)
            components_.audioOutput->stopAudio();

        // Detach anything that points into DebugManager.
        if (components_.cart)
            components_.cart->attachTraceManagerInstance(nullptr);

        if (components_.cia1)
            components_.cia1->attachTraceManagerInstance(nullptr);

        if (components_.cia2)
            components_.cia2->attachTraceManagerInstance(nullptr);

        if (components_.cpu)
            components_.cpu->attachTraceManagerInstance(nullptr);

        if (components_.pla)
            components_.pla->attachTraceManagerInstance(nullptr);

        if (components_.sid)
            components_.sid->attachTraceManagerInstance(nullptr);

        if (components_.vic)
            components_.vic->attachTraceManagerInstance(nullptr);

        // Tear down objects that hold references/callbacks
        // to the rest of the machine.
        components_.stateMgr.reset();
        components_.uiBridge.reset();
        components_.inputRouter.reset();
        components_.resetCtl.reset();

        // Detach printer before destroying MediaManager.
        if (components_.media)
            components_.media->detachPrinter();

        components_.media.reset();

        // Unregister IEC drives before destroying any drive objects.
        // Prevent stale peripheral pointers during shutdown.
        if (components_.iecBus)
        {
            const auto registered = components_.iecBus->getRegisteredPeripherals();

            for (const auto& [deviceNumber, peripheral] : registered)
            {
                if (peripheral && peripheral->asDrive())
                    components_.iecBus->unregisterDevice(deviceNumber);
            }
        }

        // Destroy drive objects while their buses are still alive.
        for (auto& drive : components_.drives)
            drive.reset();

        // The cartridge mapper may still reference the IEEE-488 bus.
        // Destroy it before MachineComponents destroys the bus.
        components_.cart.reset();

        // Nothing should point into DebugManager anymore.
        components_.debug.reset();

        // VIC must not retain a pointer to VideoOutput.
        if (components_.vic)
            components_.vic->attachIVideoSinkInstance(nullptr);

        // Release UI textures before destroying the renderer.
        if (components_.ui)
            components_.ui->releasePrinterPreviewTexture();

        // Release physical gamepad handles before SDL shuts down.
        if (components_.inputMgr)
            components_.inputMgr->closeGamepads();

        // SDL-dependent objects must die before SDLContext.
        components_.sidController.reset();
        components_.audioOutput.reset();
        components_.videoOutput.reset();

        // SDL itself is last.
        components_.sdlContext.reset();
    }
    catch (...)
    {

    }
}

bool Computer::saveStateToFile(const std::string& path)
{
    return components_.stateMgr ? components_.stateMgr->save(path) : false;
}

bool Computer::loadStateFromFile(const std::string& path)
{
    if (!components_.stateMgr)
        return false;

    // Release SDL host mouse capture before loading.
    if (components_.inputRouter && components_.inputRouter->isMouseCaptured())
    {
        if (!components_.inputRouter->setMouseCaptured(false))
            return false;
    }

    return components_.stateMgr->load(path);
}

void Computer::requestColdReset()
{
    if (components_.resetCtl)
        components_.resetCtl->coldReset();
}

void Computer::requestWarmReset()
{
    if (components_.resetCtl)
        components_.resetCtl->warmReset();
}

void Computer::requestCartridgeNMI()
{
    if (!components_.nmiLine)
        return;

    components_.nmiLine->raiseNMI(NMILine::CARTRIDGE);
    cartridgeNMIPending = true;
}

void Computer::setJoystickAttached(int port, bool flag)
{
    if (components_.inputMgr) components_.inputMgr->setJoystickAttached(port, flag);
}

void Computer::setPaddlesAttached(int port, bool flag)
{
    if (components_.inputMgr) components_.inputMgr->setPaddlesAttached(port, flag);
}

void Computer::set1541LoROM(const std::string& loROM)
{
    roms_.d1541LoROM = loROM;
    if (components_.media) components_.media->setD1541LoROM(loROM);
}

void Computer::set1541HiROM(const std::string& hiROM)
{
    roms_.d1541HiROM = hiROM;
    if (components_.media) components_.media->setD1541HiROM(hiROM);
}

void Computer::set1571ROM(const std::string& rom)
{
    roms_.d1571ROM = rom;
    if (components_.media) components_.media->setD1571ROM(rom);
}

void Computer::set1581ROM(const std::string& rom)
{
    roms_.d1581ROM = rom;
    if (components_.media) components_.media->setD1581ROM(rom);
}

void Computer::set2031LoROM(const std::string& loROM)
{
    roms_.d2031LoROM = loROM;
    if (components_.media) components_.media->setD2031LoROM(loROM);
}

void Computer::set2031HiROM(const std::string& hiROM)
{
    roms_.d2031HiROM = hiROM;
    if (components_.media) components_.media->setD2031HiROM(hiROM);
}

void Computer::set4040FDCROM(const std::string& fdcROM)
{
    roms_.d4040FDCROM = fdcROM;
    if (components_.media) components_.media->setD4040FDCROM(fdcROM);
}

void Computer::set4040LoROM(const std::string& loROM)
{
    roms_.d4040LoROM = loROM;
    if (components_.media) components_.media->setD4040LoROM(loROM);
}

void Computer::set4040HiROM1(const std::string& hiROM)
{
    roms_.d4040HiROM1 = hiROM;
    if (components_.media) components_.media->setD4040HiROM1(hiROM);
}

void Computer::set4040HiROM2(const std::string& hiROM)
{
    roms_.d4040HiROM2 = hiROM;
    if (components_.media) components_.media->setD4040HiROM2(hiROM);
}

void Computer::setMPS803ROM(const std::string& rom)
{
    roms_.mps803ROM = rom;
    if (components_.media) components_.media->setMPS803ROM(rom);
}

void Computer::attachVirtualModem()
{
    if (!components_.rs232Device)
        return;

    if (!components_.virtualModem)
        components_.virtualModem = std::make_unique<VirtualModem>();

    components_.virtualModem->reset();
    components_.rs232Device->attachEndpoint(components_.virtualModem.get());
}

void Computer::detachVirtualModem()
{
    if (components_.rs232Device)
        components_.rs232Device->detachEndpoint();

    components_.virtualModem.reset();
}

bool Computer::isVirtualModemAttached() const
{
    return components_.rs232Device && components_.virtualModem && components_.rs232Device->getEndpoint() ==
               components_.virtualModem.get();
}

bool Computer::isVirtualModemOnline() const
{
    return components_.virtualModem &&
           components_.virtualModem->isOnline();
}

void Computer::setRS232Baud(uint32_t baud)
{
    if (components_.rs232Device)
        components_.rs232Device->setBaud(baud);
}

uint32_t Computer::getRS232Baud() const
{
    return components_.rs232Device ? components_.rs232Device->getBaud() : 300;
}

void Computer::enableSwiftLink(uint16_t baseAddress)
{
    if (components_.swiftLink)
        return;

    components_.swiftLink = std::make_unique<SwiftLink>(baseAddress);

    components_.swiftLink->attachNMILineInstance(components_.nmiLine.get());
    components_.bus->attachSwiftLinkInstance(components_.swiftLink.get());

    if (components_.debug)
        components_.debug->backend().attachSwiftLinkInstance(components_.swiftLink.get());
}

void Computer::disableSwiftLink()
{
    if (!components_.swiftLink)
        return;

    detachSwiftLinkVirtualModem();

    components_.bus->attachSwiftLinkInstance(nullptr);

    if (components_.debug)
        components_.debug->backend().attachSwiftLinkInstance(nullptr);

    if (components_.nmiLine)
        components_.nmiLine->clearNMI(NMILine::SWIFTLINK);

    components_.swiftLink.reset();
}

void Computer::enableSwiftLink()
{
    enableSwiftLink(swiftLinkBaseAddress);
}

bool Computer::isSwiftLinkEnabled() const
{
    return components_.swiftLink != nullptr;
}

void Computer::setSwiftLinkBaseAddress(uint16_t address)
{
    if (address != 0xDE00 && address != 0xDF00)
        return;

    if (swiftLinkBaseAddress == address)
        return;

    const bool wasEnabled = components_.swiftLink != nullptr;
    const bool modemWasAttached = isSwiftLinkVirtualModemAttached();

    if (wasEnabled)
        disableSwiftLink();

    swiftLinkBaseAddress = address;

    if (wasEnabled)
    {
        enableSwiftLink();

        if (modemWasAttached)
            attachSwiftLinkVirtualModem();
    }
}

uint16_t Computer::getSwiftLinkBaseAddress() const
{
    return swiftLinkBaseAddress;
}

void Computer::attachSwiftLinkVirtualModem()
{
    if (!components_.swiftLink)
        return;

    if (!components_.swiftLinkVirtualModem)
        components_.swiftLinkVirtualModem = std::make_unique<VirtualModem>();

    components_.swiftLinkVirtualModem->reset();
    components_.swiftLink->attachEndpoint(components_.swiftLinkVirtualModem.get());
}

void Computer::detachSwiftLinkVirtualModem()
{
    if (components_.swiftLink)
        components_.swiftLink->detachEndpoint();

    components_.swiftLinkVirtualModem.reset();
}

bool Computer::isSwiftLinkVirtualModemAttached() const
{
    return components_.swiftLink && components_.swiftLinkVirtualModem && components_.swiftLink->hasEndpoint();
}

bool Computer::isSwiftLinkVirtualModemOnline() const
{
    return components_.swiftLinkVirtualModem && components_.swiftLinkVirtualModem->isOnline();
}

void Computer::enableTurbo232(uint16_t baseAddress)
{
    if (components_.turbo232)
        return;

    components_.turbo232 = std::make_unique<Turbo232>(baseAddress);

    components_.turbo232->attachNMILineInstance(components_.nmiLine.get());
    components_.bus->attachTurbo232Instance(components_.turbo232.get());

    if (components_.debug)
        components_.debug->backend().attachTurbo232Instance(components_.turbo232.get());
}

void Computer::disableTurbo232()
{
    if (!components_.turbo232)
        return;

    detachTurbo232VirtualModem();

    components_.bus->attachTurbo232Instance(nullptr);

    if (components_.debug)
        components_.debug->backend().attachTurbo232Instance(nullptr);

    if (components_.nmiLine)
        components_.nmiLine->clearNMI(NMILine::TURBO232);

    components_.turbo232.reset();
}

void Computer::enableTurbo232()
{
    enableTurbo232(turbo232BaseAddress);
}

bool Computer::isTurbo232Enabled() const
{
    return components_.turbo232 != nullptr;
}

void Computer::setTurbo232BaseAddress(uint16_t address)
{
    if (address != 0xDE00 && address != 0xDF00)
        return;

    if (turbo232BaseAddress == address)
        return;

    const bool wasEnabled = components_.turbo232 != nullptr;
    const bool modemWasAttached = isTurbo232VirtualModemAttached();

    if (wasEnabled)
        disableTurbo232();

    turbo232BaseAddress = address;

    if (wasEnabled)
    {
        enableTurbo232();

        if (modemWasAttached)
            attachTurbo232VirtualModem();
    }
}

uint16_t Computer::getTurbo232BaseAddress() const
{
    return turbo232BaseAddress;
}

void Computer::attachTurbo232VirtualModem()
{
    if (!components_.turbo232)
        return;

    if (!components_.turbo232VirtualModem)
        components_.turbo232VirtualModem = std::make_unique<VirtualModem>();

    components_.turbo232VirtualModem->reset();
    components_.turbo232->attachEndpoint(components_.turbo232VirtualModem.get());
}

void Computer::detachTurbo232VirtualModem()
{
    if (components_.turbo232)
        components_.turbo232->detachEndpoint();

    components_.turbo232VirtualModem.reset();
}

bool Computer::isTurbo232VirtualModemAttached() const
{
    return components_.turbo232 && components_.turbo232VirtualModem && components_.turbo232->hasEndpoint();
}

bool Computer::isTurbo232VirtualModemOnline() const
{
    return components_.turbo232VirtualModem && components_.turbo232VirtualModem->isOnline();
}

void Computer::setLogDirectory(const std::filesystem::path& path)
{
    if (components_.ui)
        components_.ui->setLogDirectory(path);
}

void Computer::setROMDirectory(const std::filesystem::path& path)
{
    if (components_.ui)
        components_.ui->setROMDirectory(path);
}

void Computer::setROMManagerPath(ROMType type, const std::string& path)
{
    switch (type)
    {
        case ROMType::BASIC:
            setBASIC_ROM(path);
            break;

        case ROMType::KERNAL:
            setKernalROM(path);
            break;

        case ROMType::Character:
            setCHAR_ROM(path);
            break;

        case ROMType::D1541Lo:
            set1541LoROM(path);
            break;

        case ROMType::D1541Hi:
            set1541HiROM(path);
            break;

        case ROMType::D1571:
            set1571ROM(path);
            break;

        case ROMType::D1581:
            set1581ROM(path);
            break;

        case ROMType::D2031Lo:
            set2031LoROM(path);
            break;

        case ROMType::D2031Hi:
            set2031HiROM(path);
            break;

        case ROMType::D4040FDC:
            set4040FDCROM(path);
            break;

        case ROMType::D4040Lo:
            set4040LoROM(path);
            break;

        case ROMType::D4040Hi1:
            set4040HiROM1(path);
            break;

        case ROMType::D4040Hi2:
            set4040HiROM2(path);
            break;

        case ROMType::MPS803:
            setMPS803ROM(path);
            break;
    }

    // Synchronize the graphical ROM Manager.
    if (components_.ui)
        components_.ui->setROMPath(type, path);
}

void Computer::enterMonitor()
{
    if (components_.debug) components_.debug->openMonitor();
}

void Computer::stepInstruction()
{
    if (components_.debug) components_.debug->stepInstruction();
}

void Computer::setJoystickConfig(int port, const JoystickMapping& cfg)
{
    if (!components_.inputMgr) return;
    components_.inputMgr->setJoystickConfig(port, cfg);
}

void Computer::setPaddlesConfig(int port, const PaddlesMapping& cfg)
{
    if (!components_.inputMgr) return;
    components_.inputMgr->setPaddlesConfig(port, cfg);
}

bool Computer::boot()
{
    EmulationSession session(*this, components_, runtime_, roms_, uiQuit);

    return session.run();
}

void Computer::tickCycle()
{
    auto& profiler = runtime_.profiler;

    const bool profileCycle = profiler.shouldSample();

    auto profile = [&](ProfileComponent component, auto&& operation)
    {
        if (!profileCycle)
        {
            operation();
            return;
        }

        const auto start = PerformanceProfiler::Clock::now();

        operation();

        const auto end = PerformanceProfiler::Clock::now();

        profiler.record(component, end - start);
    };

    if (!resumeAfterVicCycleBreakpoint)
    {
        profile(ProfileComponent::VICBegin, [&]()
        {
            components_.vic->beginCycle(profileCycle ? &profiler : nullptr);
        });

        if (components_.debug && components_.debug->monitor().checkVicCycleBreakpoint())
        {
            resumeAfterVicCycleBreakpoint = true;

            components_.debug->openMonitor();
            return;
        }
    }
    else
    {
        resumeAfterVicCycleBreakpoint = false;
    }

    // Determine whether subcycle light pen sampling
    // is required for this CPU cycle.
    const bool lightPenActive = components_.inputMgr && components_.cia1 && components_.inputMgr->isLightPenAttached();

    // Sample the resolved light pen signal in two-dot
    // intervals without advancing CIA timers.
    auto sampleLightPen = [&](uint8_t firstDot)
    {
        const uint8_t sampleEndDot = static_cast<uint8_t>(firstDot + 2);

        // Advance previously scheduled triggers before
        // sampling a potentially new falling edge.
        //
        // This must run even when no physical light pen
        // is attached because CIA1 can drive PB4 directly.
        components_.vic->advanceLightPenTrigger(sampleEndDot);

        if (!lightPenActive)
            return;

        const uint16_t rasterX = static_cast<uint16_t>(components_.vic->getRasterDot() + firstDot);
        const uint16_t rasterY = components_.vic->getCurrentRaster();

        components_.inputMgr->updateLightPenRaster(rasterX, rasterY);
        components_.cia1->updateLightPenInput(sampleEndDot);
    };

    // Execute the first VIC-II half-cycle.
    profile(ProfileComponent::VICPhi1, [&]()
    {
        components_.vic->runPhi1Phase();
    });

    // Sample the first four raster dots.
    profile(ProfileComponent::LightPen, [&]()
    {
        sampleLightPen(0);
        sampleLightPen(2);
    });

    // Update phase for tracing.
    components_.vic->setBusPhase(VicBusPhase::Phi2);

    // Execute the CPU or REU DMA cycle.
    profile(ProfileComponent::CPU, [&]()
    {
        const bool ba = components_.vic->getBA();
        const bool aec = components_.vic->getAEC();

        components_.cpu->setRDY(ba);
        components_.cpu->setAEC(aec);

        auto* reu = components_.reu.get();

        if (!reu || !reu->isEnabled() || !reu->isDMAInProgress())
        {
            components_.cpu->tick();
            return;
        }

        // DMA has been requested but has not yet
        // acquired the CPU bus.
        if (reu->isDMARequested())
        {
            if (!components_.cpu->canGrantDMABus())
            {
                // Let pending CPU write cycles finish.
                components_.cpu->tick();
                return;
            }
        }

        // Execute one DMA operation when the VIC-II
        // permits access to the system bus.
        if (ba && aec)
            reu->tickDMA();

        // The CPU cannot execute instructions while
        // DMA is acquiring or using the bus.
        components_.cpu->tickDMAStall();
    });

    // Execute the second VIC-II half-cycle.
    profile(ProfileComponent::VICPhi2, [&]()
    {
        components_.vic->runPhi2Phase();
    });

    // Sample the final four raster dots.
    profile(ProfileComponent::LightPen, [&]()
    {
        sampleLightPen(4);
        sampleLightPen(6);
    });

    if (cartridgeNMIPending)
    {
        components_.nmiLine->clearNMI(NMILine::CARTRIDGE);
        cartridgeNMIPending = false;
    }

    profile(ProfileComponent::SID, [&]()
    {
        components_.sid->tick(1);
    });

    profile(ProfileComponent::CIA1, [&]()
    {
        components_.cia1->updateTimers(1);
    });

    profile(ProfileComponent::CIA2, [&]()
    {
        components_.cia2->updateTimers(1);
    });

    profile(ProfileComponent::SerialDevices, [&]()
    {
        if (components_.swiftLink)
            components_.swiftLink->tick(1);

        if (components_.turbo232)
            components_.turbo232->tick(1);
    });

    profile(ProfileComponent::IECBus, [&]()
    {
        components_.iecBus->tick(1);
    });

    profile(ProfileComponent::IEEE488Bus, [&]()
    {
        components_.ieee488Bus->tick(1);
    });

    // ============================================================
    // Check drive breakpoints (IEC and IEEE-488)
    // ============================================================

    Drive* breakpointDrive = components_.iecBus->getDriveWithBreakpointHit();

    if (!breakpointDrive)
        breakpointDrive = components_.ieee488Bus->getDriveWithBreakpointHit();

    if (Drive* drive = breakpointDrive)
    {
        if (components_.debug)
        {
            std::ostringstream oss;

            oss << "Drive "
                << drive->getDeviceNumber()
                << " breakpoint hit at $"
                << std::hex << std::uppercase
                << std::setw(4) << std::setfill('0')
                << drive->getBreakpointHitAddress();

            components_.debug->monitor().queueAsyncLine(oss.str());

            drive->clearBreakpointHit();

            components_.debug->openMonitor();
        }

        return;
    }

    // ============================================================
    // Check drive watchpoints (IEC and IEEE-488)
    // ============================================================

    Drive* watchpointDrive = components_.iecBus->getDriveWithWatchpointHit();

    if (!watchpointDrive)
        watchpointDrive = components_.ieee488Bus->getDriveWithWatchpointHit();

    if (Drive* drive = watchpointDrive)
    {
        if (components_.debug)
        {
            std::ostringstream oss;

            oss << "Drive "
                << drive->getDeviceNumber()
                << " "
                << (drive->getWatchpointHitType() ==
                    Drive::DriveWatchpoint::Type::Read
                        ? "READ"
                        : "WRITE")
                << " watchpoint hit at $"
                << std::hex << std::uppercase
                << std::setw(4) << std::setfill('0')
                << drive->getWatchpointHitAddress()
                << " value=$"
                << std::setw(2)
                << static_cast<unsigned>(
                       drive->getWatchpointHitValue());

            components_.debug->monitor().queueAsyncLine(oss.str());

            // Clear this specific hit so resuming doesn't immediately
            // reopen the monitor for the same access.
            drive->clearWatchpointHit();

            components_.debug->openMonitor();
        }

        return;
    }

    profile(ProfileComponent::Cartridge, [&]()
    {
        if (auto* mapper = components_.cart->getMapper())
            mapper->tick(1);
    });

    // Pixel composition and raster advancement happen after Phi2.
    profile(ProfileComponent::VICEnd, [&]()
    {
        components_.vic->endCycle();
    });
}

const PerformanceStats& Computer::getPerformanceStats() const
{
    return runtime_.performance;
}

void Computer::resetPerformanceStats()
{
    runtime_.performance.reset();
}

void Computer::startPerformanceProfiler()
{
    runtime_.profiler.start();
}

void Computer::stopPerformanceProfiler()
{
    runtime_.profiler.stop();
}

void Computer::resetPerformanceProfiler()
{
    runtime_.profiler.reset();
}

const PerformanceProfiler& Computer::getPerformanceProfiler() const
{
    return runtime_.profiler;
}

double Computer::getTargetFPS() const
{
    return runtime_.cpuCfg->frameRate;
}

MediaLoadResult Computer::warmReset()
{
    if (!components_.resetCtl)
        return MediaLoadResult::fail("Reset controller unavailable.");

    const MediaLoadResult result = components_.resetCtl->warmReset();

    if (!result.success)
        return result;

    // Discard any partially executed VIC cycle.
    resumeAfterVicCycleBreakpoint = false;

    return MediaLoadResult::ok();
}

MediaLoadResult Computer::coldReset()
{
    if (!components_.resetCtl)
        return MediaLoadResult::fail("Reset controller unavailable.");

    const MediaLoadResult result = components_.resetCtl->coldReset();

    if (!result.success)
        return result;

    // Discard any partially executed VIC cycle.
    resumeAfterVicCycleBreakpoint = false;

    return MediaLoadResult::ok();
}

void Computer::setVideoMode(const std::string& mode)
{
    if (components_.resetCtl) components_.resetCtl->setVideoMode(mode);
}

bool Computer::loadSIDConfiguration(const std::string& filename)
{
    if (!components_.sid || !components_.sidController)
        return false;

    // This function is intended for startup only.
    if (components_.sid->getSIDCount() != 1)
        return false;

    std::vector<SIDManager::SIDConfig> configs;

    if (!SIDConfiguration::load(filename, configs))
        return false;

    const auto* currentPrimary = components_.sid->getSIDConfig(0);

    if (!currentPrimary)
        return false;

    // Preserve the original configuration for rollback.
    const auto originalPrimary = *currentPrimary;

    std::vector<uint8_t> addedIDs;

    addedIDs.reserve(configs.size());

    auto rollback = [&]()
    {
        for (uint8_t id : addedIDs)
            removeSID(id);

        setSIDModel(0, originalPrimary.model);
        setSIDVolume(0, originalPrimary.volume);
        setSIDPanning(0, originalPrimary.panning);
        setSIDMuted(0, originalPrimary.muted);
    };

    // Restore primary SID configuration.
    const auto& primary = configs.front();

    if (!setSIDModel(0, primary.model) ||
        !setSIDVolume(0, primary.volume) ||
        !setSIDPanning(0, primary.panning) ||
        !setSIDMuted(0, primary.muted))
    {
        rollback();
        return false;
    }

    // Install additional SID chips.
    for (const auto& config : configs)
    {
        if (config.id == 0)
            continue;

        if (!addSID(config))
        {
            rollback();
            return false;
        }

        addedIDs.push_back(config.id);
    }

    return true;
}

bool Computer::saveSIDConfiguration(const std::string& filename) const
{
    if (!components_.sid)
        return false;

    const auto configs = components_.sid->getSIDConfigs();

    if (configs.empty())
        return false;

    return SIDConfiguration::save(filename, configs);
}

void Computer::setSIDModel(const std::string& model)
{
    if (components_.resetCtl) components_.resetCtl->setSIDModel(model);
}

bool Computer::addSID(const SIDManager::SIDConfig& config)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->addSID(config);
}

bool Computer::removeSID(uint8_t id)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->removeSID(id);
}

bool Computer::setSIDEnabled(uint8_t id, bool enabled)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->setSIDEnabled(id, enabled);
}

bool Computer::setSIDModel(uint8_t id, SIDModel model)
{
    if (!components_.sidController)
        return false;

    if (!components_.sidController->setSIDModel(id, model))
        return false;

    if (id == 0)
        sidModel_ = model;

    return true;
}

bool Computer::setSIDAddress(uint8_t id, uint16_t address)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->setSIDAddress(id, address);
}

bool Computer::setSIDVolume(uint8_t id, uint8_t volume)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->setSIDVolume(id, volume);
}

bool Computer::setSIDPanning(uint8_t id, int8_t panning)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->setSIDPanning(id, panning);
}

bool Computer::setSIDMuted(uint8_t id, bool muted)
{
    if (!components_.sidController)
        return false;

    return components_.sidController->setSIDMuted(id, muted);
}

double Computer::getCPUClockHz() const
{
    return cpuCfg_ ? cpuCfg_->clockSpeedHz : 0.0;
}

void Computer::wireUp()
{
    MachineBuilder::assemble(this, components_, runtime_, roms_);
}
