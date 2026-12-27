// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <chrono>
#include <filesystem>
#include "AudioOutput.h"
#include "CPUTiming.h"
#include "Drive/Drive.h"
#include "MachineComponents.h"
#include "MachineRunTimeState.h"
#include "StateManager.h"

StateManager::StateManager(MachineComponents& components, MachineRuntimeState& runtime) :
      components_(components),
      runtime_(runtime)
{

}

StateManager::~StateManager() = default;

bool StateManager::save(const std::string& path)
{
        // Initialize writer
    StateWriter wrtr(kStateVersion);
    wrtr.beginFile();

    // SYS0 = Core system config
    wrtr.beginChunk("SYS0");

    // Dump SYS0 schema version
    wrtr.writeU32(2);

    // Dump Video mode
    wrtr.writeU8(static_cast<uint8_t>(runtime_.videoMode));

    // Dump SID model
    wrtr.writeU8(static_cast<uint8_t>(runtime_.sidModel));

    // Dump CPU timing ID
    const uint8_t cpuTimingId = (runtime_.videoMode == VideoMode::NTSC) ? 0 : 1;
    wrtr.writeU8(cpuTimingId);

    // Dump UI pause state
    wrtr.writeBool(runtime_.uiPaused.load());

    // Dump Bus priming flags
    wrtr.writeBool(runtime_.pendingBusPrime);
    wrtr.writeBool(runtime_.busPrimedAfterBoot);

    // Dump Drive config
    wrtr.writeU8(16);
    for (int i = 0; i < 16; ++i)
    {
        const bool present = (components_.drives[i] != nullptr);
        wrtr.writeBool(present);

        if (present)
        {
            wrtr.writeU8(static_cast<uint8_t>(components_.drives[i]->getDriveModel()));
            wrtr.writeU8(static_cast<uint8_t>(components_.drives[i]->getDeviceNumber()));
        }
    }

    // Save printer configuration.
    const bool printerAttached = components_.printer != nullptr;

    wrtr.writeBool(printerAttached);

    if (printerAttached)
    {
        // Printer model ID:
        // 1 = Commodore MPS-803
        wrtr.writeU8(1);

        wrtr.writeU8(static_cast<uint8_t>(components_.printer->getDeviceNumber()));
    }

    wrtr.endChunk(); // end SYS0

    // -------------------------
    // Device chunks (next)
    // -------------------------
    components_.cpu->saveState(wrtr);
    components_.cpu6510Port->saveState(wrtr);
    components_.cia1->saveState(wrtr);
    components_.cia2->saveState(wrtr);
    components_.dataBus->saveState(wrtr);
    components_.vic->saveState(wrtr);
    components_.sid->saveState(wrtr);
    components_.mem->saveState(wrtr);
    components_.iecBus->saveState(wrtr);

    // Save attached printer hardware and paper state.
    if (components_.printer)
        components_.printer->saveState(wrtr);

    components_.userPortRS232Adapter->saveState(wrtr);
    components_.rs232Device->saveState(wrtr);

    // Save media state before drive hardware state.
    // During loading, disk images must be mounted
    // before restoring drive CPU and GCR state.
    components_.media->saveState(wrtr);

    // Save all installed disk drives
    for (const auto& drive : components_.drives)
    {
        if (drive)
            drive->saveState(wrtr);
    }

    // Save input and control port peripheral state
    components_.inputMgr->saveState(wrtr);

    // Save cartridge state if attached
    if (components_.media->getState().cartAttached) components_.cart->saveState(wrtr);

    // -----------------------------------------
    // Save IEEE-488 bus state
    // -----------------------------------------
    if (components_.ieee488Bus)
    {
        wrtr.beginChunk("I488");

        wrtr.writeU32(2); // IEEE-488 state format

        components_.ieee488Bus->saveState(wrtr);

        wrtr.endChunk();
    }

    // Save Cassette and tape state if attached
    if (components_.media->getState().tapeAttached) components_.cass->saveState(wrtr);

    // Save REU state if attached
    if (components_.media->getState().reuEnabled) components_.reu->saveState(wrtr);

    // Write file
    return wrtr.writeToFile(path);
}

bool StateManager::load(const std::string& path)
{
    AudioOutput::AudioLockGuard audioGuard(*components_.audioOutput);

    if (!audioGuard.isLocked())
        return false;

    std::filesystem::path rollbackPath;
    bool rollbackReady = false;

    // Remove the temporary rollback file.
    auto cleanupRollback = [&]()
    {
        if (!rollbackPath.empty())
        {
            std::error_code ec;
            std::filesystem::remove(rollbackPath, ec);
        }
    };

    // Attempt rollback without allowing another exception
    // to escape the original error handler.
    auto restoreRollback = [&]() -> bool
    {
        if (!rollbackReady)
            return false;

        try
        {
            if (!loadInternal(rollbackPath.string()))
                return false;

            if (components_.inputMgr)
                components_.inputMgr->postLoadState();

            components_.audioOutput->clearQueuedAudio();

            return true;
        }
        catch (...)
        {
            return false;
        }
    };

    try
    {
        rollbackPath =
            std::filesystem::temp_directory_path() /
            (
                "commodore_state_rollback_" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav"
            );

        // Capture the current machine state before loading.
        if (!save(rollbackPath.string()))
        {
            cleanupRollback();
            return false;
        }

        rollbackReady = true;

        // Attempt the requested state load.
        if (loadInternal(path))
        {
            if (components_.inputMgr)
                components_.inputMgr->postLoadState();

            components_.audioOutput->clearQueuedAudio();

            cleanupRollback();
            return true;
        }
    }
    catch (const std::exception& e)
    {
        #ifdef Debug
        std::cerr << "State load exception: "
                  << e.what() << "\n";
        #endif
    }
    catch (...)
    {
        #ifdef Debug
        std::cerr << "Unknown exception while loading state.\n";
        #endif
    }

    // Restore the original machine state if a valid
    // rollback file was successfully created.
    if (rollbackReady)
    {
        if (!restoreRollback())
        {
            std::cerr
                << "State load failed and rollback "
                << "could not be restored.\n"
                << "Recovery state retained at: "
                << rollbackPath << "\n";

            // Retain the recovery file for manual recovery.
            return false;
        }
    }

    cleanupRollback();

    return false;
}

bool StateManager::loadInternal(const std::string& path)
{
    StateReader rdr;

    // Load the save-state file.
    if (!rdr.loadFromFile(path))
    {
        #ifdef Debug
        std::cerr << "Unable to load .sav file!\n";
        #endif

        return false;
    }

    // Validate the save-state header.
    if (!rdr.readFileHeader())
    {
        #ifdef Debug
        std::cerr << "Invalid save-state header.\n";
        #endif

        return false;
    }

    // Reject unsupported file format versions.
    if (rdr.version() != kStateVersion)
    {
        #ifdef Debug
        std::cerr << "Unsupported save-state version: "
                  << rdr.version()
                  << " (supported version: "
                  << kStateVersion << ")\n";
        #endif

        return false;
    }

    // Process the first chunk
    StateReader::Chunk chunk;
    if (!rdr.nextChunk(chunk))
        return false;

    if (std::memcmp(chunk.tag, "SYS0", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t sysVer = 0;
    if (!rdr.readU32(sysVer)) return false;
    if (sysVer != 1 && sysVer != 2) return false;

    // Read and validate video mode.
    uint8_t mode = 0;

    if (!rdr.readU8(mode))
        return false;

    if (mode != static_cast<uint8_t>(VideoMode::NTSC) && mode != static_cast<uint8_t>(VideoMode::PAL))
        return false;

    // Read and validate SID model.
    uint8_t model = 0;

    if (!rdr.readU8(model))
        return false;

    if (model != static_cast<uint8_t>(SIDModel::MOS6581) && model != static_cast<uint8_t>(SIDModel::MOS8580))
        return false;

    // Read and validate CPU timing.
    uint8_t cpuTimingID = 0;

    if (!rdr.readU8(cpuTimingID))
        return false;

    if (cpuTimingID > 1)
        return false;

    // CPU timing must agree with the saved video mode.
    const uint8_t expectedTimingID = (mode == static_cast<uint8_t>(VideoMode::NTSC)) ? 0 : 1;

    if (cpuTimingID != expectedTimingID)
        return false;

    // Apply the validated system configuration.
    runtime_.videoMode = static_cast<VideoMode>(mode);
    runtime_.sidModel = static_cast<SIDModel>(model);
    runtime_.cpuCfg = cpuTimingID ? &PAL_CPU : &NTSC_CPU;

    components_.sid->setMode(runtime_.videoMode);

    // Restore uiPaused
    bool tmpPaused = false;
    if (!rdr.readBool(tmpPaused)) return false;
    runtime_.uiPaused.store(tmpPaused);

    // Restore bus pending status
    if (!rdr.readBool(runtime_.pendingBusPrime)) return false;
    if (!rdr.readBool(runtime_.busPrimedAfterBoot)) return false;

    // Restore drive config from SYS0
    uint8_t driveCount = 0;
    if (!rdr.readU8(driveCount)) return false;

    // Remove the current drive configuration before recreating the saved one
    for (int dev = 8; dev <= 11; ++dev)
    {
        if (!components_.drives[dev])
            continue;

        components_.iecBus->unregisterDevice(dev);
        components_.drives[dev].reset();
    }

    // Clamp to our fixed array size just in case
    const uint8_t maxDrives = (driveCount > 16) ? 16 : driveCount;

    for (uint8_t i = 0; i < maxDrives; ++i)
    {
        bool present = false;
        if (!rdr.readBool(present)) return false;

        if (present)
        {
            uint8_t modelU8 = 0;
            uint8_t deviceNumber = 0;

            if (!rdr.readU8(modelU8))                           return false;
            if (!rdr.readU8(deviceNumber))                      return false;

            if (deviceNumber >= components_.drives.size())      return false;

            const DriveModel driveModel =
                static_cast<DriveModel>(modelU8);

            if (driveModel == DriveModel::None)                 return false;

            if (!components_.media->ensureDriveExists
                (
                    static_cast<int>(deviceNumber),
                    driveModel
                ))
            {
                return false;
            }
        }
    }

    // Consume any unsupported records beyond our 16 drive slots
    for (uint8_t i = maxDrives; i < driveCount; ++i)
    {
        bool present = false;
        if (!rdr.readBool(present)) return false;

        if (present)
        {
            uint8_t modelU8 = 0;
            uint8_t deviceNumber = 0;

            if (!rdr.readU8(modelU8))                           return false;
            if (!rdr.readU8(deviceNumber))                      return false;
        }
    }

    // Restore printer configuration.
    bool printerAttached = false;

    uint8_t printerModel = 0;
    uint8_t printerDevice = 0;

    if (sysVer >= 2)
    {
        if (!rdr.readBool(printerAttached))
            return false;

        if (printerAttached)
        {
            if (!rdr.readU8(printerModel) || !rdr.readU8(printerDevice))
                return false;

            // Currently only the MPS-803 is supported.
            if (printerModel != 1)
                return false;

            if (printerDevice != 4 && printerDevice != 5)
                return false;
        }
    }

    // Determine whether the existing printer can be reused.
    const bool reusePrinter = printerAttached && components_.printer && components_.printer->getDeviceNumber() == printerDevice &&
        components_.printer->isROMLoaded();

    // Remove the existing printer only when necessary.
    if (components_.printer && !reusePrinter)
    {
        if (!components_.media->detachPrinter())
            return false;
    }

    // Recreate the saved printer when necessary.
    if (printerAttached && !reusePrinter)
    {
        const auto result = components_.media->attachMPS803(printerDevice);

        if (!result.success)
        {
            std::cerr << "[StateManager] Unable to restore printer: " << result.error << '\n';
            return false;
        }
    }

    rdr.exitChunkPayload(chunk);

    // Track which reconstructed drive slots have already consumed a state chunk.
    // This allows multiple drives of the same model to restore correctly.
    std::array<bool, 16> driveStateRestored{};
    driveStateRestored.fill(false);

    auto restoreDriveState =
        [&](DriveModel expectedModel,
            const StateReader::Chunk& driveChunk) -> bool
    {
        for (size_t i = 0; i < components_.drives.size(); ++i)
        {
            if (driveStateRestored[i])
                continue;

            if (!components_.drives[i])
                continue;

            if (components_.drives[i]->getDriveModel() != expectedModel)
                continue;

            if (!components_.drives[i]->loadState(driveChunk, rdr))
                return false;

            driveStateRestored[i] = true;
            return true;
        }

        return false;
    };

    bool printerStateRestored = false;
    bool printerIECStateRestored = false;
    bool sidStateRestored = false;
    bool cpuStateRestored = false;
    bool cpuPortStateRestored = false;
    bool cia1StateRestored = false;
    bool cia2StateRestored = false;
    bool vicStateRestored = false;
    bool memoryStateRestored = false;
    bool mediaStateRestored = false;
    bool cartridgeStateRestored = false;
    bool cassetteStateRestored = false;
    bool reuStateRestored = false;
    bool cpuExtendedStateRestored = false;
    bool cia1ExtendedStateRestored = false;
    bool cia2ExtendedStateRestored = false;
    bool vicExtendedStateRestored = false;
    bool dataBusStateRestored = false;
    bool inputStateRestored = false;
    bool rs232AdapterStateRestored = false;
    bool rs232DeviceStateRestored = false;
    bool ieee488StateRestored = false;

    while (rdr.cursor() < rdr.size())
    {
        // A failed chunk read before EOF indicates
        // a malformed or truncated save state.
        if (!rdr.nextChunk(chunk))
            return false;

        const bool isCPU = (std::memcmp(chunk.tag, "CPU0", 4) == 0) ||
                           (std::memcmp(chunk.tag, "CPUX", 4) == 0);

        const bool isCPUPort = (std::memcmp(chunk.tag, "CPUP", 4) == 0);

        const bool isCIA1 = (std::memcmp(chunk.tag, "CIA1", 4) == 0) ||
                            (std::memcmp(chunk.tag, "CI1X", 4) == 0);

        const bool isCIA2 = (std::memcmp(chunk.tag, "CIA2", 4) == 0) ||
                            (std::memcmp(chunk.tag, "CI2X", 4) == 0);

        const bool isDataBus = std::memcmp(chunk.tag, "OBUS", 4) == 0;

        const bool isVIC = (std::memcmp(chunk.tag, "VIC0", 4) == 0) ||
                           (std::memcmp(chunk.tag, "VICX", 4) == 0);

        const bool isSID = (std::memcmp(chunk.tag, "SIDM", 4) == 0);

        #ifdef Debug
        std::cout << "CHUNK: "
                  << char(chunk.tag[0]) << char(chunk.tag[1])
                  << char(chunk.tag[2]) << char(chunk.tag[3])
                  << "\n";
        #endif

        if (isCPU)
        {
            if (!components_.cpu->loadState(chunk, rdr))
                return false;

            if (std::memcmp(chunk.tag, "CPU0", 4) == 0)
                cpuStateRestored = true;
            else
                cpuExtendedStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded processor\n";
            #endif
        }
        else if (isCPUPort)
        {
            if (!components_.cpu6510Port->loadState(chunk, rdr))
                return false;

            cpuPortStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded CPU 6510 port\n";
            #endif
        }
        else if (isCIA1)
        {
            if (!components_.cia1->loadState(chunk, rdr))
                return false;

            if (std::memcmp(chunk.tag, "CIA1", 4) == 0)
                cia1StateRestored = true;
            else
                cia1ExtendedStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded CIA1\n";
            #endif
        }
        else if (isCIA2)
        {
            if (!components_.cia2->loadState(chunk, rdr))
                return false;

            if (std::memcmp(chunk.tag, "CIA2", 4) == 0)
                cia2StateRestored = true;
            else
                cia2ExtendedStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded CIA2\n";
            #endif
        }
        else if (isDataBus)
        {
            if (!components_.dataBus->loadState(chunk, rdr))
                return false;

            dataBusStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded DataBusLatch\n";
            #endif
        }
        else if (isVIC)
        {
            if (!components_.vic->loadState(chunk, rdr))
                return false;

            if (std::memcmp(chunk.tag, "VIC0", 4) == 0)
                vicStateRestored = true;
            else
                vicExtendedStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded VIC\n";
            #endif
        }
        else if (isSID)
        {
            if (sidStateRestored)
                return false;

            if (!components_.sid->loadState(chunk, rdr))
                return false;

            // Synchronize the runtime SID model with the restored primary SID
            const auto* primaryConfig = components_.sid->getSIDConfig(0);

            if (!primaryConfig)
                return false;

            runtime_.sidModel = primaryConfig->model;

            sidStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded SID Manager\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "MEM0", 4) == 0)
        {
            if (!components_.mem->loadState(chunk, rdr))
                return false;

            memoryStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded memory\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "IEC0", 4) == 0)
        {
            if (!components_.iecBus->loadState(chunk, rdr)) return false;
            printerIECStateRestored = true;
            #ifdef Debug
            std::cout << "Loaded IECBUS\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "P803", 4) == 0)
        {
            if (!printerAttached || !components_.printer || printerStateRestored || !printerIECStateRestored)
                return false;

            if (!components_.printer->loadState(chunk, rdr))
                return false;

            printerStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded MPS-803 printer\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "INPT", 4) == 0)
        {
            if (!components_.inputMgr->loadState(chunk, rdr))
                return false;

            inputStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded Input\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "MED0", 4) == 0)
        {
            if (!components_.media->loadState(chunk, rdr))
                return false;

            mediaStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded Media Manager\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "CART", 4) == 0)
        {
            components_.bus->setCartridgeAttached(true);
            components_.pla->setCartridgeAttached(true);

            if (!components_.cart->loadState(chunk, rdr))
                return false;

            cartridgeStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded Cartridge\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "I488", 4) == 0)
        {
            if (!components_.ieee488Bus)
                return false;

            rdr.enterChunkPayload(chunk);

            uint32_t version = 0;

            bool ok = rdr.readU32(version);

            if (ok && version != 1 && version != 2)
                ok = false;

            if (ok)
                ok = components_.ieee488Bus->loadState(rdr, version);

            rdr.exitChunkPayload(chunk);

            if (!ok)
                return false;

            ieee488StateRestored = true;

            #ifdef Debug
            std::cout << "Loaded IEEE-488 bus\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "CASS", 4) == 0)
        {
            if (components_.media->isTapeAttached())
                components_.media->restoreTapeMountOnlyFromState();

            if (!components_.cass->loadState(chunk, rdr))
                return false;

            cassetteStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded Cassette\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "TAP0", 4) == 0 || std::memcmp(chunk.tag, "DMP0", 4) == 0)
        {
            // Cassette hardware and tape image must already
            // be restored before restoring playback state.
            if (!cassetteStateRestored)
                return false;

            if (!components_.cass->loadState(chunk, rdr))
                return false;

            #ifdef Debug
            std::cout << "Loaded Tape Playback State\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "REU0", 4) == 0)
        {
            if (!components_.reu->loadState(chunk, rdr))
                return false;

            reuStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded REU\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "D541", 4) == 0)
        {
            if (!restoreDriveState(DriveModel::D1541, chunk))
                return false;

            #ifdef Debug
            std::cout << "Loaded 1541 drive\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "D157", 4) == 0)
        {
            if (!restoreDriveState(DriveModel::D1571, chunk))
                return false;

            #ifdef Debug
            std::cout << "Loaded 1571 drive\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "D158", 4) == 0)
        {
            if (!restoreDriveState(DriveModel::D1581, chunk))
                return false;

            #ifdef Debug
            std::cout << "Loaded 1581 drive\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "D231", 4) == 0)
        {
            if (!restoreDriveState(DriveModel::D2031, chunk))
                return false;

            #ifdef Debug
            std::cout << "Loaded 2031 drive\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "4040", 4) == 0)
        {
            if (!restoreDriveState(DriveModel::D4040, chunk))
                return false;

            #ifdef Debug
            std::cout << "Loaded 4040 drive\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "UR23", 4) == 0)
        {
            if (!components_.userPortRS232Adapter->loadState(chunk, rdr))
                return false;

            rs232AdapterStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded User Port RS232 Adapter\n";
            #endif
        }
        else if (std::memcmp(chunk.tag, "RS23", 4) == 0)
        {
            if (!components_.rs232Device->loadState(chunk, rdr))
                return false;

            rs232DeviceStateRestored = true;

            #ifdef Debug
            std::cout << "Loaded RS232 Device\n";
            #endif
        }
        else
        {
            rdr.skipChunk(chunk);
        }
    }

    // Media configuration is required for every save state.
    if (!mediaStateRestored)
        return false;

    // Attached peripherals must have corresponding
    // hardware state chunks.
    const auto& mediaState = components_.media->getState();

    if (mediaState.cartAttached && !cartridgeStateRestored)
        return false;

    if (mediaState.tapeAttached && !cassetteStateRestored)
        return false;

    if (mediaState.reuEnabled && !reuStateRestored)
        return false;

    // Every reconstructed disk drive must have a
    // corresponding hardware state chunk.
    for (size_t i = 0; i < components_.drives.size(); ++i)
    {
        if (components_.drives[i] && !driveStateRestored[i])
        {
            #ifdef Debug
            std::cerr << "Missing hardware state for drive "
                      << i << "\n";
            #endif

            return false;
        }
    }

    // An attached printer must have both hardware
    // and IEC state present in the save file.
    if (printerAttached && (!printerStateRestored || !printerIECStateRestored))
        return false;

    // Reject incomplete machine states.
    if (!cpuStateRestored ||
        !cpuExtendedStateRestored ||
        !cpuPortStateRestored ||
        !cia1StateRestored ||
        !cia1ExtendedStateRestored ||
        !cia2StateRestored ||
        !cia2ExtendedStateRestored ||
        !vicStateRestored ||
        !vicExtendedStateRestored ||
        !memoryStateRestored ||
        !sidStateRestored ||
        !dataBusStateRestored ||
        !printerIECStateRestored ||
        !inputStateRestored ||
        !rs232AdapterStateRestored ||
        !rs232DeviceStateRestored)
    {
        return false;
    }

    // IEEE-488 state is required when the bus exists.
    if (components_.ieee488Bus && !ieee488StateRestored)
        return false;

    components_.cpu->postLoadState();
    components_.userPortRS232Adapter->postLoadState();

    return true;
}
