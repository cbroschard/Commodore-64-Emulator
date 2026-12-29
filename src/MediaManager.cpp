// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "MediaManager.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "Cartridge/ICartridgeHost.h"
#include "Cartridge/IEEE488Mapper.h"
#include "Cartridge/IHasButton.h"
#include "Cartridge/IHasIDE64Storage.h"
#include "Cartridge/IHasSwitch.h"
#include "DebugManager.h"
#include "Drive/D1541.h"
#include "Drive/D1571.h"
#include "Drive/D1581.h"
#include "Drive/D2031.h"
#include "Drive/D4040.h"
#include "Drive/Drive.h"
#include "Drive/IDriveIndicatorView.h"
#include "Drive/IDrivePositionView.h"
#include "Drive/IDriveUiView.h"
#include "IEC/IECDriveSync.h"
#include "MachineComponents.h"
#include "Printer/MPS803.h"
#include "Printer/PrinterExporter.h"
#include "Debug/MLMonitorBackend.h"

MediaManager::MediaManager(MachineComponents& components,
                           ICartridgeHost* host,
                           std::string D1541LoROM,
                           std::string D1541HiROM,
                           std::string D1571ROM,
                           std::string D1581ROM,
                           std::string D2031LoROM,
                           std::string D2031HiROM,
                           std::string D4040FDCROM,
                           std::string D4040LoROM,
                           std::string D4040HiROM1,
                           std::string D4040HiROM2,
                           std::function<void()> requestBusPrimeCallback,
                           std::function<MediaLoadResult()> coldResetCallback)
    : components_(components),
      host_(host),
      D1541LoROM_(std::move(D1541LoROM)),
      D1541HiROM_(std::move(D1541HiROM)),
      D1571ROM_(std::move(D1571ROM)),
      D1581ROM_(std::move(D1581ROM)),
      D2031LoROM_(std::move(D2031LoROM)),
      D2031HiROM_(std::move(D2031HiROM)),
      D4040FDCROM_(std::move(D4040FDCROM)),
      D4040LoROM_(std::move(D4040LoROM)),
      D4040HiROM1_(std::move(D4040HiROM1)),
      D4040HiROM2_(std::move(D4040HiROM2)),
      t64LoadPending_(false),
      t64LoadDelay_(0),
      requestBusPrime_(std::move(requestBusPrimeCallback)),
      coldReset_(std::move(coldResetCallback))
{
    state_.prgDelay = 140;
}

void MediaManager::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("MED0");
    wrtr.writeU32(2); // version

    // Dump Cartridge
    wrtr.writeBool(state_.cartAttached);
    wrtr.writeString(state_.cartPath);

    // Dump TAP
    wrtr.writeBool(state_.tapeAttached);
    wrtr.writeString(state_.tapePath);

    // Dump PRG
    wrtr.writeBool(state_.prgAttached);
    wrtr.writeString(state_.prgPath);
    wrtr.writeU32(static_cast<uint32_t>(state_.prgDelay));
    wrtr.writeBool(state_.prgLoaded);

    const bool hasPrgImage = !prgImage_.empty();
    wrtr.writeBool(hasPrgImage);
    if (hasPrgImage)
        wrtr.writeVectorU8(prgImage_);

    // Dump Tape
    wrtr.writeBool(state_.tapeAttached);
    wrtr.writeString(state_.tapePath);

    // -----------------------------------------
    // Drive mount table (8..11)
    // -----------------------------------------
    constexpr uint8_t kFirstDev = 8;
    constexpr uint8_t kLastDev  = 11;

    wrtr.writeU8(kFirstDev);
    wrtr.writeU8(kLastDev);

    for (uint8_t dev = kFirstDev; dev <= kLastDev; ++dev)
    {
        Drive* drive = components_.drives[dev].get();

        const bool present = (drive != nullptr);

        wrtr.writeBool(present);

        if (!present)
            continue;

        // Drive model
        wrtr.writeU8(static_cast<uint8_t>(drive->getDriveModel()));

        // Discover physical disk mechanisms.
        const auto hardware = drive->enumerateDriveHardware();

        std::vector<DriveMechanismDebugView> mechanisms;

        for (const auto& component : hardware)
        {
            if (component.type != DriveHardwareType::Mechanism)
                continue;

            DriveMechanismDebugView debug;

            if (!drive->getHardwareMechanismDebug(component.id, debug))
                continue;

            mechanisms.push_back(std::move(debug));
        }

        // Compatibility fallback for single-mechanism drives.
        if (mechanisms.empty())
        {
            DriveMechanismDebugView debug;

            debug.mechanismId = 0;
            debug.diskInserted = drive->isDiskLoaded();

            if (debug.diskInserted)
                debug.diskPath = drive->getCurrentDiskPath();

            mechanisms.push_back(std::move(debug));
        }

        // Number of mechanisms.
        wrtr.writeU32(static_cast<uint32_t>(mechanisms.size()));

        // Save each mechanism independently.
        for (const auto& mechanism : mechanisms)
        {
            wrtr.writeU32(mechanism.mechanismId);
            wrtr.writeBool(mechanism.diskInserted);

            wrtr.writeString(mechanism.diskInserted ? mechanism.diskPath : std::string{});
        }
    }

    // Dump REU attachment
    wrtr.writeBool(state_.reuEnabled);
    wrtr.writeU8(static_cast<uint8_t>(state_.reuModel));

    wrtr.endChunk();
}

bool MediaManager::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "MED0", 4) == 0)
    {
        rdr.enterChunkPayload(chunk);

        uint32_t ver = 0;
        if (!rdr.readU32(ver))                                  { rdr.exitChunkPayload(chunk); return false; }
        if (ver != 1 && ver != 2)                               { rdr.exitChunkPayload(chunk); return false; }

        // Cartridge
        if (!rdr.readBool(state_.cartAttached))                 { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readString(state_.cartPath))                   { rdr.exitChunkPayload(chunk); return false; }

        // Tape
        if (!rdr.readBool(state_.tapeAttached))                 { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readString(state_.tapePath))                   { rdr.exitChunkPayload(chunk); return false; }

        // PRG
        if (!rdr.readBool(state_.prgAttached))                  { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readString(state_.prgPath))                    { rdr.exitChunkPayload(chunk); return false; }

        uint32_t delayU32 = 0;
        if (!rdr.readU32(delayU32))                             { rdr.exitChunkPayload(chunk); return false; }
        state_.prgDelay = static_cast<int>(delayU32);

        if (!rdr.readBool(state_.prgLoaded))                    { rdr.exitChunkPayload(chunk); return false; }

        bool hasPrgImage = false;
        if (!rdr.readBool(hasPrgImage))                         { rdr.exitChunkPayload(chunk); return false; }

        prgImage_.clear();
        if (hasPrgImage)
        {
            if (!rdr.readVectorU8(prgImage_))                   { rdr.exitChunkPayload(chunk); return false; }
        }

        // Tape
        if (!rdr.readBool(state_.tapeAttached))                 { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readString(state_.tapePath))                   { rdr.exitChunkPayload(chunk); return false; }

        // -----------------------------------------
        // Drive mount table (8..11)
        // -----------------------------------------
        uint8_t firstDev = 0;
        uint8_t lastDev = 0;

        if (!rdr.readU8(firstDev))                              { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(lastDev))                               { rdr.exitChunkPayload(chunk); return false; }

        // Validate device range.
        if (firstDev < 8 || lastDev > 11 || firstDev > lastDev) { rdr.exitChunkPayload(chunk); return false; }

        for (int dev = firstDev; dev <= lastDev; ++dev)
        {
            bool present = false;

            if (!rdr.readBool(present))                         { rdr.exitChunkPayload(chunk); return false; }

            // -------------------------------------
            // Version 1: Legacy single-disk format
            // -------------------------------------
            if (ver == 1)
            {
                uint8_t modelId = 0;
                bool hasDisk = false;
                std::string diskPath;

                if (!rdr.readU8(modelId) || !rdr.readBool(hasDisk) || !rdr.readString(diskPath))
                {
                    rdr.exitChunkPayload(chunk);
                    return false;
                }

                if (!present)
                    continue;

                if (!isValidDriveModelId(modelId))
                {
                    rdr.exitChunkPayload(chunk);
                    return false;
                }

                const DriveModel model =
                    static_cast<DriveModel>(modelId);

                if (model == DriveModel::None)
                    continue;

                if (!ensureDriveExists(dev, model))
                {
                    rdr.exitChunkPayload(chunk);
                    return false;
                }

                if (hasDisk && !diskPath.empty())
                {
                    if (!components_.drives[dev]->mountDiskToMechanism(0, diskPath))
                    {
                        rdr.exitChunkPayload(chunk);
                        return false;
                    }
                }

                continue;
            }

            // -------------------------------------
            // Version 2: Multiple mechanisms
            // -------------------------------------

            // Version 2 writes no additional fields
            // when the drive is absent.
            if (!present)
                continue;

            uint8_t modelId = 0;

            if (!rdr.readU8(modelId))
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            if (!isValidDriveModelId(modelId))
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            const DriveModel model = static_cast<DriveModel>(modelId);

            if (model == DriveModel::None)
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            uint32_t mechanismCount = 0;

            if (!rdr.readU32(mechanismCount))
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            // Prevent unreasonable mechanism counts
            // from corrupted save-state files.
            if (mechanismCount == 0 || mechanismCount > 16)
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            // Ensure the correct drive exists before
            // restoring its mounted media.
            if (!ensureDriveExists(dev, model))
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            Drive* drive = components_.drives[dev].get();

            if (!drive)
            {
                rdr.exitChunkPayload(chunk);
                return false;
            }

            for (uint32_t i = 0; i < mechanismCount; ++i)
            {
                uint32_t mechanismId = 0;
                bool hasDisk = false;
                std::string diskPath;

                if (!rdr.readU32(mechanismId) || !rdr.readBool(hasDisk) || !rdr.readString(diskPath))
                {
                    rdr.exitChunkPayload(chunk);
                    return false;
                }

                // -------------------------------------
                // Restore mechanism media
                // -------------------------------------
                if (!hasDisk)
                {
                    // The saved mechanism was empty.
                    // Remove any currently mounted disk.
                    if (!drive->unmountDiskFromMechanism(mechanismId))
                    {
                        std::cerr
                            << "[MediaManager] Failed to eject disk "
                            << "from drive " << dev
                            << " mechanism " << mechanismId
                            << '\n';

                        rdr.exitChunkPayload(chunk);
                        return false;
                    }

                    continue;
                }

                // A populated mechanism must have an image path.
                if (diskPath.empty())
                {
                    rdr.exitChunkPayload(chunk);
                    return false;
                }

                // Mount the saved disk in its original mechanism.
                if (!drive->mountDiskToMechanism(mechanismId, diskPath))
                {
                    std::cerr
                        << "[MediaManager] Failed to restore disk "
                        << diskPath
                        << " in drive " << dev
                        << " mechanism " << mechanismId
                        << '\n';

                    rdr.exitChunkPayload(chunk);
                    return false;
                }
            }
        }

        // REU attachment
        bool reuEnabled = false;

        if (!rdr.readBool(reuEnabled))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        uint8_t reuModelId = 0;

        if (!rdr.readU8(reuModelId))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        const REUModel restoredModel = static_cast<REUModel>(reuModelId);

        if (!components_.reu || !components_.bus || (reuEnabled && bytesForREUModel(restoredModel) == 0) ||
            (!reuEnabled && restoredModel != REUModel::None))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        // Restore hardware without triggering a cold reset.
        components_.reu->setModel(restoredModel);

        components_.bus->attachREUInstance(components_.reu.get());

        state_.reuEnabled = reuEnabled;
        state_.reuModel = restoredModel;

        rdr.exitChunkPayload(chunk);
        return true;
    }

    // Not our chunk
    return false;
}

std::string MediaManager::lowerExt(const std::string& path)
{
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string ext = path.substr(dot);
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext;
}

bool MediaManager::isExtCompatible(DriveModel model, const std::string& ext)
{
    switch (model)
    {
        case DriveModel::None:
            return false;
        case DriveModel::D1541:
            return (ext == ".d64" || ext == ".g64" || ext == ".nib");
        case DriveModel::D1571:
            return (ext == ".d64" || ext == ".g64" || ext == ".g71" || ext == ".nib" || ext == ".d71");
        case DriveModel::D1581:
            return (ext == ".d81");
        case DriveModel::D2031:
            return ext == ".d64" || ext == ".g64" || ext == ".nib";
        case DriveModel::D4040:
            return ext == ".d64";
    }
    return false;
}

MediaLoadResult MediaManager::attachDiskImage(int deviceNum, DriveModel model, const std::string& path, uint32_t mechanism)
{
    if (path.empty())
        return MediaLoadResult::fail("No disk image was selected.");

    if (deviceNum < 8 || deviceNum > 11)
        return MediaLoadResult::fail("Invalid drive device number.");

    if (model == DriveModel::None)
        return MediaLoadResult::fail("Invalid drive model.");

    const std::string ext = lowerExt(path);

    if (!isExtCompatible(model, ext))
    {
        return MediaLoadResult::fail(
            "The selected disk image format is not compatible "
            "with the selected drive model.");
    }

    try
    {
        // Do not replace a different drive model.
        if (components_.drives[deviceNum])
        {
            if (components_.drives[deviceNum]->getDriveModel() != model)
            {
                return MediaLoadResult::fail(
                    "The selected device already has a different "
                    "drive model. Remove the existing drive before "
                    "changing its type.");
            }
        }

        // Validate firmware when creating a new drive.
        if (!components_.drives[deviceNum])
        {
            const auto romResult = validateDriveROMs(model);

            if (!romResult.success)
                return romResult;
        }

        // Create and attach the drive if necessary.
        if (!ensureDriveExists(deviceNum, model))
            return MediaLoadResult::fail("Unable to create or attach the selected disk drive.");

        Drive* drive = components_.drives[deviceNum].get();

        if (!drive)
            return MediaLoadResult::fail("The selected drive is unavailable.");

        // Insert the disk into the requested mechanism.
        // Each drive determines which mechanisms it supports.
        const bool inserted = drive->mountDiskToMechanism(mechanism, path);

        if (!inserted)
        {
            return MediaLoadResult::fail(
                "The disk image could not be inserted. "
                "It may be invalid, corrupted, unsupported, "
                "or the previous disk could not be saved.");
        }

        // Update media state only after successful insertion.
        state_.diskAttached = true;

        state_.diskPath = "Drive " + std::to_string(deviceNum) + " Mechanism " + std::to_string(mechanism) + ": " + path;

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        return MediaLoadResult::fail(e.what());
    }
}

MediaLoadResult MediaManager::attachPRGImage(PRGLoadMode mode)
{
    if (state_.prgPath.empty())
        return MediaLoadResult::fail("No program image was selected.");

    if (mode == PRGLoadMode::KeepCartridge && !canLoadPRGWithCartridge())
    {
        state_.prgAttached = false;
        state_.prgLoaded = false;
        state_.prgDelay = 0;
        prgImage_.clear();

        return MediaLoadResult::fail(
            "The attached cartridge does not support "
            "loading external programs.\n\n"
            "Use Load Program instead.");
    }

    const std::string path = state_.prgPath;

    try
    {
        // Validate and read the program before resetting the machine
        // or detaching a cartridge.
        if (!loadPrgImage())
        {
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;
            prgImage_.clear();

            return MediaLoadResult::fail(
                "Unable to read the program image. "
                "The file may be missing, empty, or corrupted."
            );
        }

        // Check for a P00 wrapper.
        size_t pos = 0;

        if (lowerExt(path) == ".p00")
        {
            if (prgImage_.size() < 28 || std::memcmp(prgImage_.data(), "C64File", 7) != 0)
            {
                state_.prgAttached = false;
                state_.prgLoaded = false;
                state_.prgDelay = 0;
                prgImage_.clear();

                return MediaLoadResult::fail("Invalid P00 file header.");
            }

            pos = 26;
        }

        if (pos + 2 >= prgImage_.size())
        {
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;
            prgImage_.clear();

            return MediaLoadResult::fail(
                "The program image does not contain a valid "
                "load address and program data."
            );
        }

        // Check that the program fits in C64 memory.
        const uint16_t loadAddr = static_cast<uint16_t>(prgImage_[pos]) |(static_cast<uint16_t>(prgImage_[pos + 1]) << 8);
        const size_t programSize = prgImage_.size() - (pos + 2);

        if (programSize > 0x10000u - loadAddr)
        {
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;
            prgImage_.clear();

            return MediaLoadResult::fail(
                "The program exceeds the available 64 KB "
                "C64 address space."
            );
        }

        // Reject program images containing less than 4 bytes of actual data.
        if (programSize < 4)
        {
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;
            prgImage_.clear();

            return MediaLoadResult::fail("The program image contains insufficient program data.");
        }

        // File validation succeeded.
        prgLoadMode_ = mode;

        state_.prgAttached = false;
        state_.prgLoaded = false;
        state_.prgDelay = 0;

        if (state_.cartAttached)
        {
            if (mode == PRGLoadMode::Standalone)
            {
                // Standalone PRGs require the cartridge to be removed.
                // Abort if the cartridge cannot be safely detached.
                const MediaLoadResult detachResult = detachCRTImage();

                if (!detachResult.success)
                    return MediaLoadResult::fail("Cannot load standalone PRG: " + detachResult.error);
            }
        }
        else
        {
            const MediaLoadResult result = coldReset_ ? coldReset_() : MediaLoadResult::fail("Cold reset callback unavailable.");

            if (!result.success)
            {
                prgImage_.clear();
                return MediaLoadResult::fail("Unable to load program:\n\n" + result.error);
            }
        }

        // Queue the validated program.
        state_.prgAttached = true;
        state_.prgLoaded = false;
        state_.prgDelay = 140;

        #ifdef Debug
        std::cout << "Queued program: " << path << "\n";
        #endif

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        state_.prgAttached = false;
        state_.prgLoaded = false;
        state_.prgDelay = 0;
        prgImage_.clear();

        return MediaLoadResult::fail(e.what());
    }
}

MediaLoadResult MediaManager::attachCRTImage()
{
    if (state_.cartPath.empty())
        return MediaLoadResult::fail("No cartridge image was selected.");

    const std::string path = state_.cartPath;

    // Clear any existing cartridge before loading the new image.
    state_.cartAttached = false;

    components_.bus->setCartridgeAttached(false);
    components_.pla->setCartridgeAttached(false);

    try
    {
        // Reset cartridge state and reconnect its dependencies.
        recreateCartridge();

        if (!components_.cart)
        {
            state_.cartPath.clear();

            return MediaLoadResult::fail("The cartridge subsystem is not available.");
        }

        // Load and validate the selected cartridge.
        if (!components_.cart->loadROM(path))
        {
            // Ensure no partially loaded cartridge remains active.
            recreateCartridge();

            state_.cartAttached = false;
            state_.cartPath.clear();

            return MediaLoadResult::fail(
                "The cartridge image could not be loaded. "
                "It may have an invalid CRT header, contain "
                "corrupted chip data, or use an unsupported "
                "cartridge type."
            );
        }


        // Cartridge successfully loaded.
        state_.cartAttached = true;

        // Determine which drive interface the cartridge provides.
        const bool ieee488Active = dynamic_cast<IEEE488Mapper*>(components_.cart->getMapper()) != nullptr;

        // Remove drives that do not belong to the selected
        // interface. detachDiskImage() flushes pending writes,
        // disconnects the correct bus and destroys the drive.
        for (int dev = 8; dev <= 11; ++dev)
        {
            const auto& drive = components_.drives[dev];

            if (!drive)
                continue;

            const bool isIEEE488 = drive->getDriveModel() == DriveModel::D2031 || drive->getDriveModel() == DriveModel::D4040;

            if (ieee488Active != isIEEE488)
            {
                if (!detachDiskImage(dev))
                    return MediaLoadResult::fail("Cannot switch cartridge interface: "
                                                  "a drive has unsaved disk data.");
            }
        }

        components_.bus->setCartridgeAttached(true);
        components_.pla->setCartridgeAttached(true);

        // Preserve existing cartridge reset behavior.
        const MediaLoadResult result = coldReset_ ? coldReset_() : MediaLoadResult::fail("Cold reset callback unavailable.");

        if (!result.success)
            return MediaLoadResult::fail("The cartridge was attached, but the " "required cold reset failed:\n\n" + result.error);

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        // Return to a safe detached state.
        state_.cartAttached = false;
        state_.cartPath.clear();

        components_.bus->setCartridgeAttached(false);
        components_.pla->setCartridgeAttached(false);

        // Avoid letting cleanup throw while handling an error.
        try
        {
            recreateCartridge();
        }
        catch (const std::exception&)
        {
            // Preserve the original failure reason.
        }

        return MediaLoadResult::fail(e.what());
    }
}

MediaLoadResult MediaManager::attachMPS803(int deviceNum)
{
    if (!components_.iecBus)
    {
        return MediaLoadResult::fail(
            "The IEC bus is unavailable.");
    }

    if (deviceNum != 4 && deviceNum != 5)
    {
        return MediaLoadResult::fail(
            "Invalid printer device number. "
            "The MPS-803 supports device 4 or 5.");
    }

    if (components_.printer)
    {
        return MediaLoadResult::fail(
            "A printer is already attached. "
            "Detach the existing printer first.");
    }

    const auto romResult = validatePrinterROMs();

    if (!romResult.success)
        return romResult;

    if (components_.iecBus->getDevice(deviceNum))
    {
        return MediaLoadResult::fail(
            "IEC device " +
            std::to_string(deviceNum) +
            " is already registered.");
    }

    // Create the printer.
    auto printer = std::make_unique<MPS803>(deviceNum);

    // Load the printer character ROM.
    if (!printer->loadROM(MPS803ROM_))
    {
        return MediaLoadResult::fail(
            "Unable to load the MPS-803 character ROM. "
            "The ROM may be invalid or unsupported.");
    }

    printer->reset();

    // Register the printer with the IEC bus.
    if (!components_.iecBus->registerDevice(deviceNum, printer.get(), printer.get()))
    {
        return MediaLoadResult::fail(
            "Unable to register the MPS-803 "
            "with the IEC bus.");
    }

    // Transfer ownership to MachineComponents.
    components_.printer = std::move(printer);

    return MediaLoadResult::ok();
}

MediaLoadResult MediaManager::attachT64Image()
{
    if (!components_.cass)
        return MediaLoadResult::fail("Cassette hardware unavailable.");

    if (state_.tapePath.empty())
        return MediaLoadResult::fail("No T64 image was selected.");

    if (!coldReset_)
        return MediaLoadResult::fail("Cold reset callback unavailable.");

    t64LoadPending_ = false;
    t64LoadDelay_ = 0;

    state_.tapeAttached = false;

    // Stop and eject any existing cassette.
    components_.cass->stop();
    components_.cass->eject();

    if (!components_.cass->loadCassette(state_.tapePath, videoMode_))
    {
        state_.tapePath.clear();
        return MediaLoadResult::fail("Unable to load the T64 image. " "The file may be invalid or corrupted.");
    }

    if (!components_.cass->isT64())
    {
        components_.cass->eject();
        state_.tapePath.clear();
        return MediaLoadResult::fail("The selected image is not a valid T64 file.");
    }

    const MediaLoadResult result = coldReset_();

    // The image remains mounted even if reset fails.
    state_.tapeAttached = true;

    if (!result.success)
        return MediaLoadResult::fail("The T64 image was mounted, but the " "required cold reset failed:\n\n" + result.error);

    t64LoadPending_ = true;
    t64LoadDelay_ = 140;

    return MediaLoadResult::ok();
}

bool MediaManager::attachRawTapeImage()
{
    if (!components_.cass)
        return false;

    t64LoadPending_ = false;
    t64LoadDelay_ = 0;

    if (state_.tapePath.empty())
        return false;

    state_.tapeAttached = false;

    if (!components_.cass->loadCassette(state_.tapePath, videoMode_))
    {
        #ifdef Debug
        std::cerr << "Unable to load tape: "
                  << state_.tapePath << std::endl;
        #endif

        state_.tapePath.clear();
        return false;
    }

    state_.tapeAttached = true;

    return true;
}

MediaLoadResult MediaManager::attachREU(REUModel model)
{
    if (model == REUModel::None)
        return detachREU();

    if (!components_.reu || !components_.bus)
        return MediaLoadResult::fail("REU hardware is unavailable.");

    if (bytesForREUModel(model) == 0)
        return MediaLoadResult::fail("Invalid REU model.");

    if (state_.reuEnabled && state_.reuModel == model)
        return MediaLoadResult::ok();

    if (!coldReset_)
        return MediaLoadResult::fail( "Cold reset callback unavailable.");

    const MediaLoadResult result = coldReset_();

    if (!result.success)
        return MediaLoadResult::fail("Unable to attach REU:\n\n" + result.error);

    components_.reu->setModel(model);

    components_.bus->attachREUInstance(components_.reu.get());

    state_.reuEnabled = true;
    state_.reuModel = model;

    return MediaLoadResult::ok();
}

bool MediaManager::loadSelectedT64Entry()
{
    if (!components_.cass || !components_.bus || !components_.cass->isT64())
        return false;

    const T64LoadResult result = components_.cass->t64LoadPrgIntoMemory();

    if (!result.success)
        return false;

    // Non-BASIC programs must be executed manually.
    if (result.prgStart != BASIC_PRG_START)
        return true;

    // Cassette::t64LoadPrgIntoMemory() already initializes
    // the BASIC pointers and KERNAL end-of-load address.
    //
    // Do not scan BASIC line pointers because unconventional
    // launchers may contain machine-language instructions
    // where a BASIC line pointer would normally exist.

    // Queue RUN in the keyboard buffer.
    const uint8_t runKeys[4] =
    {
        0x52, 0x55, 0x4E, 0x0D
    };

    components_.bus->writeDirect(0xC6, 4);

    for (int i = 0; i < 4; ++i)
        components_.bus->writeDirect(0x0277 + i, runKeys[i]);

    return true;
}

void MediaManager::fillT64EntryViews(std::vector<EmulatorUI::T64EntryView>& out, size_t& selected) const
{
    out.clear();
    selected = 0;

    if (!components_.cass || !components_.cass->isT64())
        return;

    const auto& entries = components_.cass->getT64Entries();

    out.reserve(entries.size());

    for (size_t i = 0; i < entries.size(); ++i)
    {
        EmulatorUI::T64EntryView view;

        view.index = i;
        view.filename = entries[i].filename;
        view.startAddress = entries[i].startAddress;
        view.endAddress = entries[i].endAddress;

        out.push_back(std::move(view));
    }

    selected = components_.cass->getSelectedT64Entry();
}

bool MediaManager::selectT64Entry(size_t index)
{
    if (!components_.cass || !components_.cass->isT64())
        return false;

    return components_.cass->selectT64Entry(index);
}

MediaLoadResult MediaManager::queueSelectedT64Entry()
{
    if (!components_.cass || !components_.cass->isT64())
        return MediaLoadResult::fail("No T64 image is currently attached.");

    if (!coldReset_)
        return MediaLoadResult::fail("Cold reset callback unavailable.");

    t64LoadPending_ = false;
    t64LoadDelay_ = 0;

    state_.tapeAttached = false;

    const MediaLoadResult result = coldReset_();

    state_.tapeAttached = true;

    if (!result.success)
        return MediaLoadResult::fail("Unable to load the selected T64 entry:\n\n" + result.error);

    t64LoadPending_ = true;
    t64LoadDelay_ = 140;

    return MediaLoadResult::ok();
}

MediaLoadResult MediaManager::createBlankDisk(int deviceNum, DriveModel model, const std::string& path)
{
    if (path.empty())
        return MediaLoadResult::fail("No disk image filename was specified.");

    if (deviceNum < 8 || deviceNum > 11)
        return MediaLoadResult::fail("Invalid drive device number.");

    if (model == DriveModel::None)
        return MediaLoadResult::fail("Invalid drive model.");

    const std::string ext = lowerExt(path);

    if (!isExtCompatible(model, ext))
        return MediaLoadResult::fail("Disk format is incompatible with the selected drive.");

    const DiskFormat format = diskFormatForDriveModel(model);

    if (format == DiskFormat::Unknown)
        return MediaLoadResult::fail("Unsupported disk creation format.");

    // Ensure the filename matches the actual disk format.
    if ((format == DiskFormat::D64 && ext != ".d64") || (format == DiskFormat::D71 && ext != ".d71") ||
        (format == DiskFormat::D81 && ext != ".d81"))
    {
        return MediaLoadResult::fail("The filename extension does not match " "the disk format being created.");
    }

    try
    {
        // Never overwrite an existing disk image.
        if (std::filesystem::exists(path))
            return MediaLoadResult::fail("A file already exists at the selected location.");

        // Do not replace an existing drive with a different model.
        if (components_.drives[deviceNum])
        {
            if (components_.drives[deviceNum]->getDriveModel() != model)
                return MediaLoadResult::fail("The device already has a different drive model.");
        }

        // Validate firmware before creating a new drive.
        if (!components_.drives[deviceNum])
        {
            const auto romResult = validateDriveROMs(model);

            if (!romResult.success)
                return romResult;
        }

        if (!ensureDriveExists(deviceNum, model))
            return MediaLoadResult::fail("Unable to initialize the selected disk drive.");

        DiskFactory factory;

        auto disk = factory.createBlank(path, format, "BLANK", "00");

        if (!disk)
            return MediaLoadResult::fail("Unable to create or save the blank disk image. "
                                         "Check the destination path and write permissions.");

        const MediaLoadResult result = attachDiskImage(deviceNum, model, path);

        if (!result.success)
            return MediaLoadResult::fail("The disk image was created, but could not " "be mounted:\n\n" + result.error);

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        return MediaLoadResult::fail(e.what());
    }
}

bool MediaManager::ejectDiskImage(int deviceNum, uint32_t mechanism)
{
    if (deviceNum < 8 || deviceNum > 11)
        return false;

    Drive* drive = components_.drives[deviceNum].get();

    // No drive is attached.
    if (!drive)
        return false;

    //
    // Eject media through the shared Drive interface.
    // Each drive validates its own mechanism IDs.
    //
    if (!drive->unmountDiskFromMechanism(mechanism))
    {
        std::cerr
            << "[MediaManager] Failed to eject disk from "
            << "drive " << deviceNum
            << " mechanism " << mechanism
            << '\n';

        return false;
    }

    // Refresh the global disk attachment state.
    state_.diskAttached = false;
    state_.diskPath.clear();

    for (int dev = 8; dev <= 11; ++dev)
    {
        Drive* remaining = components_.drives[dev].get();

        if (!remaining)
            continue;

        if (auto* d4040 = dynamic_cast<D4040*>(remaining))
        {
            // Check both 4040 mechanisms independently.
            for (uint32_t unit = 0; unit < 2; ++unit)
            {
                if (d4040->isDiskLoaded(static_cast<uint8_t>(unit)))
                {
                    state_.diskAttached = true;

                    state_.diskPath = "Drive " + std::to_string(dev) + " Mechanism " + std::to_string(unit) + ": " +
                        d4040->getDiskPath(static_cast<uint8_t>(unit));

                    break;
                }
            }
        }
        else if (remaining->isDiskLoaded())
        {
            state_.diskAttached = true;
            state_.diskPath = "Drive " + std::to_string(dev) + ": " + remaining->getCurrentDiskPath();
        }

        if (state_.diskAttached)
            break;
    }

    return true;
}

bool MediaManager::detachDiskImage(int dev)
{
    if (dev < 8 || dev > 11)
        return false;

    auto& drive = components_.drives[dev];

    if (!drive)
        return true;

    const DriveModel model = drive->getDriveModel();

    if (auto* d4040 = dynamic_cast<D4040*>(drive.get()))
    {
        if (!d4040->tryUnloadAllDisks())
        {
            std::cerr << "[MediaManager] D4040 device "
                      << dev
                      << " cannot be detached: disk save failed\n";
            return false;
        }
    }
    else
    {
        // Save pending changes before removing the drive.
        if (!drive->tryFlushAndSaveDisk())
        {
            std::cerr
                << "[MediaManager] Drive "
                << dev
                << " cannot be detached: disk save failed\n";

            return false;
        }

        // Eject the disk using the drive's own cleanup logic.
        drive->unloadDisk();

        // Never destroy a drive if its disk is still mounted.
        if (drive->isDiskLoaded())
        {
            std::cerr
                << "[MediaManager] Drive "
                << dev
                << " cannot be detached: disk remains mounted\n";

            return false;
        }
    }

    // Disconnect from the appropriate bus.
    if (model == DriveModel::D2031 || model == DriveModel::D4040)
    {
        if (components_.ieee488Bus)
            components_.ieee488Bus->detachDevice(static_cast<IEEE488Bus::DeviceId>(dev));
    }
    else
    {
        if (components_.iecBus)
            components_.iecBus->unregisterDevice(dev);
    }

    drive.reset();

    state_.diskAttached = false;
    state_.diskPath.clear();

    for (int device = 8; device <= 11; ++device)
    {
        const auto& remaining = components_.drives[device];

        if (remaining && remaining->isDiskLoaded())
        {
            state_.diskAttached = true;
            state_.diskPath = "Drive " + std::to_string(device) + ": " + remaining->getCurrentDiskPath();
            break;
        }
    }

    return true;
}

MediaLoadResult MediaManager::detachCRTImage()
{
    if (!state_.cartAttached)
        return MediaLoadResult::ok();

    // --------------------------------------------------
    // Detach IEEE-488 drives before removing the cartridge.
    // --------------------------------------------------
    // The 2031 depends on the IEEE-488 interface provided
    // by the cartridge. Preserve IEC drives.
    //
    // Use detachDiskImage() so pending disk writes are
    // flushed and the drive is removed from its bus.
    // --------------------------------------------------

    // First, verify that every IEEE-488 drive can save its disks.
    // Do not detach any drives until all save checks succeed.
    for (int dev = 8; dev <= 11; ++dev)
    {
        const auto& drive = components_.drives[dev];

        if (!drive)
            continue;

        const DriveModel model = drive->getDriveModel();

        if (model != DriveModel::D2031 && model != DriveModel::D4040)
            continue;

        if (!drive->tryFlushAndSaveDisk())
        {
            std::cerr
                << "[MediaManager] Cannot detach IEEE-488 cartridge: "
                << "drive " << dev
                << " has unsaved disk changes.\n";

            return MediaLoadResult::fail("Unable to save pending disk changes on IEEE-488 drive " + std::to_string(dev) + ".");
        }
    }

    // All save checks succeeded.
    // Now safely detach the IEEE-488 drives.
    for (int dev = 8; dev <= 11; ++dev)
    {
        const auto& drive = components_.drives[dev];

        if (!drive)
            continue;

        const DriveModel model = drive->getDriveModel();

        if (model != DriveModel::D2031 && model != DriveModel::D4040)
            continue;

        if (!detachDiskImage(dev))
        {
            std::cerr
                << "[MediaManager] Cannot detach IEEE-488 cartridge: "
                << "failed to detach drive " << dev << ".\n";

            return MediaLoadResult::fail("Unable to save pending disk changes on IEEE-488 drive " + std::to_string(dev) + ".");
        }
    }

    // --------------------------------------------------
    // Detach the cartridge.
    // --------------------------------------------------

    state_.cartAttached = false;
    state_.cartPath.clear();

    components_.bus->setCartridgeAttached(false);
    components_.pla->setCartridgeAttached(false);

    recreateCartridge();

    const MediaLoadResult result = coldReset_ ? coldReset_() : MediaLoadResult::fail("Cold reset callback unavailable.");

    if (!result.success)
        return MediaLoadResult::fail("The cartridge was detached, but the " "required cold reset failed:\n\n" + result.error);

    return MediaLoadResult::ok();
}

bool MediaManager::detachPrinter()
{
    if (!components_.printer)
        return false;

    const int deviceNum = components_.printer->getDeviceNumber();

    if (components_.iecBus)
        components_.iecBus->unregisterDevice(deviceNum);

    components_.printer.reset();
    printerPaperSnapshot_.reset();

    std::cout
        << "[MediaManager] Detached printer from IEC device "
        << deviceNum
        << '\n';

    return true;
}

MediaLoadResult MediaManager::detachREU()
{
    if (!state_.reuEnabled && state_.reuModel == REUModel::None)
        return MediaLoadResult::ok();

    if (!components_.reu)
        return MediaLoadResult::fail("REU hardware is unavailable.");

    if (!coldReset_)
        return MediaLoadResult::fail("Cold reset callback unavailable.");

    const MediaLoadResult result = coldReset_();

    if (!result.success)
        return MediaLoadResult::fail("Unable to detach REU:\n\n" + result.error);

    components_.reu->setModel(REUModel::None);

    state_.reuEnabled = false;
    state_.reuModel = REUModel::None;

    return MediaLoadResult::ok();
}

bool MediaManager::resetDrive(int deviceNum)
{
    // Validate Commodore device number.
    if (deviceNum < 8 || deviceNum > 11)
        return false;

    Drive* drive = components_.drives[deviceNum].get();

    // No drive attached to this device number.
    if (!drive)
        return false;

    if (!drive->tryFlushAndSaveDisk())
    {
        std::cerr
            << "[MediaManager] Drive reset aborted: "
            << "Unable to save pending disk changes.\n";

        return false;
    }

    // Reset drive CPUs, controllers and hardware.
    // Mounted disk images remain attached.
    drive->reset();

    return true;
}

bool MediaManager::resetPrinter()
{
    if (!components_.printer)
        return false;

    components_.printer->reset();

    return true;
}

bool MediaManager::isPrinterAttached() const
{
    return components_.printer != nullptr;
}

bool MediaManager::setPrinterOnline(bool online)
{
    if (!components_.printer)
        return false;

    components_.printer->setOnline(online);

    return true;
}

void MediaManager::fillPrinterStatusView(EmulatorUI::PrinterStatusView& out) const
{
    out = EmulatorUI::PrinterStatusView{};

    Printer* printer = components_.printer.get();

    if (!printer)
    {
        printerPaperSnapshot_.reset();
        return;
    }

    out.attached = true;
    out.online = printer->isOnline();
    out.romLoaded = printer->isROMLoaded();

    out.deviceNum = printer->getDeviceNumber();
    out.modelName = printer->getPrinterModelName();

    out.bytesReceived = printer->getPrintBuffer().size();
    PrinterOutput& paper = printer->getOutput();

    // Only regenerate the snapshot when paper changes.
    if (!printerPaperSnapshot_ || paper.isDirty())
    {
        auto pages = std::make_shared<std::vector<PrinterOutput::Page>>();
        pages->reserve(paper.getPageCount());

        for (std::size_t i = 0; i < paper.getPageCount(); ++i)
            pages->push_back(paper.getPage(i));

        printerPaperSnapshot_ = std::move(pages);
        paper.clearDirty();
    }

    out.pages = printerPaperSnapshot_;
}

bool MediaManager::printerLineFeed()
{
    if (!components_.printer)
        return false;

    components_.printer->feedLine();

    return true;
}

bool MediaManager::printerFormFeed()
{
    if (!components_.printer)
        return false;

    components_.printer->formFeed();

    return true;
}

bool MediaManager::printerClearCurrentPage()
{
    if (!components_.printer)
        return false;

    components_.printer->clearCurrentPage();

    return true;
}

bool MediaManager::printerClearAllPages()
{
    if (!components_.printer)
        return false;

    components_.printer->clearAllPages();

    return true;
}

MediaLoadResult MediaManager::exportPrinterPNG(const std::string& path, std::size_t pageIndex)
{
    if (!components_.printer)
        return MediaLoadResult::fail("No printer attached.");

    const auto& paper = components_.printer->getOutput();

    if (pageIndex >= paper.getPageCount())
        return MediaLoadResult::fail("The selected printer page is unavailable.");

    return PrinterExporter::exportPNG(paper.getPage(pageIndex), path);
}

MediaLoadResult MediaManager::exportPrinterPDF(const std::string& path)
{
    if (!components_.printer)
        return MediaLoadResult::fail("No printer attached.");

    try
    {
        const auto& paper = components_.printer->getOutput();

        std::vector<PrinterOutput::Page> pages;

        pages.reserve(paper.getPageCount());

        for (std::size_t i = 0; i < paper.getPageCount(); ++i)
            pages.push_back(paper.getPage(i));

        return PrinterExporter::exportPDF(pages, path);
    }
    catch (const std::exception& e)
    {
        return MediaLoadResult::fail(e.what());
    }
}

bool MediaManager::loadIDE64Image(uint32_t deviceIndex, const std::string& path, bool readOnly)
{
    if (!components_.cart)
        return false;

    CartridgeMapper* mapper = components_.cart->getMapper();
    if (!mapper)
        return false;

    auto* ide64 = dynamic_cast<IHasIDE64Storage*>(mapper);
    if (!ide64)
        return false;

    return ide64->loadIDE64Image(deviceIndex, path, readOnly);
}

bool MediaManager::createIDE64Image(uint32_t deviceIndex, const std::string& path, uint32_t sectors)
{
    if (!components_.cart)
        return false;

    CartridgeMapper* mapper = components_.cart->getMapper();
    if (!mapper)
        return false;

    auto* ide64 = dynamic_cast<IHasIDE64Storage*>(mapper);
    if (!ide64)
        return false;

    return ide64->createIDE64Image(deviceIndex, path, sectors);
}

bool MediaManager::saveIDE64Image(uint32_t deviceIndex)
{
    if (!components_.cart)
        return false;

    CartridgeMapper* mapper = components_.cart->getMapper();
    if (!mapper)
        return false;

    auto* ide64 = dynamic_cast<IHasIDE64Storage*>(mapper);
    if (!ide64)
        return false;

    return ide64->saveIDE64Image(deviceIndex);
}

bool MediaManager::ejectIDE64Image(uint32_t deviceIndex)
{
    if (!components_.cart)
        return false;

    CartridgeMapper* mapper = components_.cart->getMapper();
    if (!mapper)
        return false;

    auto* ide64 = dynamic_cast<IHasIDE64Storage*>(mapper);
    if (!ide64)
        return false;

    return ide64->ejectIDE64Image(deviceIndex);
}

bool MediaManager::canLoadPRGWithCartridge() const
{
    if (!state_.cartAttached || !components_.cart)
        return false;

    const CartridgeMapper* mapper = components_.cart->getMapper();
    return mapper && mapper->supportsPRGLoading();
}

const Cartridge* MediaManager::getCartridge() const
{
    return components_.cart.get();
}

Cartridge* MediaManager::getCartridge()
{
    return components_.cart.get();
}

void MediaManager::pressButton(uint32_t index)
{
    if (!components_.cart) return;

    auto* mapper = components_.cart->getMapper();
    if (auto* hb = dynamic_cast<IHasButton*>(mapper))
    {
        hb->pressButton(index);
    }
}

void MediaManager::setCartSwitch(uint32_t switchIndex, uint32_t switchPos)
{
    if (!state_.cartAttached) return;

    Cartridge* cart = getCartridge();   // uses the new non-const getter
    if (!cart) return;

    CartridgeMapper* mapper = cart->getMapper(); // assumes you also have non-const getMapper()
    if (!mapper) return;

    if (auto* hs = dynamic_cast<IHasSwitch*>(mapper))
    {
        hs->setSwitchPosition(switchIndex, switchPos);
    }
}

void MediaManager::restoreCartridgeFromState()
{
    // First, make sure "no cart" is the baseline
    components_.bus->setCartridgeAttached(false);
    components_.pla->setCartridgeAttached(false);

    if (!state_.cartAttached || state_.cartPath.empty())
        return;

    recreateCartridge();

    if (!components_.cart->loadROM(state_.cartPath))
    {
        #ifdef Debug
        std::cout << "Restore cartridge failed: " << state_.cartPath << "\n";
        #endif
        state_.cartAttached = false;
        state_.cartPath.clear();
        return;
    }

    components_.bus->setCartridgeAttached(true);
    components_.pla->setCartridgeAttached(true);
}

void MediaManager::restoreTapeMountOnlyFromState()
{
    // Clear first
    if (!state_.tapeAttached || state_.tapePath.empty())
        return;

    // Just mount tape image; DO NOT load PRG into RAM; DO NOT inject RUN
    components_.cass->stop();
    components_.cass->eject();

    if (!components_.cass->loadCassette(state_.tapePath, videoMode_))
    {
        state_.tapeAttached = false;
        state_.tapePath.clear();
        return;
    }
}

bool MediaManager::ensureDriveExists(int deviceNum, DriveModel model)
{
    if (deviceNum < 8 || deviceNum > 11)
        return false;

    if (model == DriveModel::None)
        return false;

    // Validate the required bus before modifying an existing drive.
    if (model == DriveModel::D2031 || model == DriveModel::D4040)
    {
        if (!components_.ieee488Bus)
            return false;
    }
    else
    {
        if (!components_.iecBus)
            return false;
    }

    auto& slot = components_.drives[deviceNum];

    // Reuse an existing drive of the correct model.
    if (slot && slot->getDriveModel() == model)
        return true;

    // Validate firmware before modifying any existing drive.
    const auto romResult = validateDriveROMs(model);

    if (!romResult.success)
    {
        std::cerr
            << "[MediaManager] "
            << romResult.error << '\n';

        return false;
    }

    // Different model: disconnect only if safe.
    if (slot)
    {
        if (!detachDiskImage(deviceNum))
            return false;
    }

    // Construct the requested drive.
    switch (model)
    {
        case DriveModel::D1541:
        {
            slot = std::make_unique<D1541>(
                deviceNum,
                D1541LoROM_,
                D1541HiROM_);
            break;
        }

        case DriveModel::D1571:
        {
            slot = std::make_unique<D1571>(
                deviceNum,
                D1571ROM_);
            break;
        }

        case DriveModel::D1581:
        {
            slot = std::make_unique<D1581>(
                deviceNum,
                D1581ROM_);
            break;
        }

        case DriveModel::D2031:
        {
            slot = std::make_unique<D2031>(
                deviceNum,
                D2031LoROM_,
                D2031HiROM_);
            break;
        }

        case DriveModel::D4040:
        {
            slot = std::make_unique<D4040>(
                deviceNum,
                D4040FDCROM_,
                D4040LoROM_,
                D4040HiROM1_,
                D4040HiROM2_);
            break;
        }

        case DriveModel::None:
        default:
            return false;
    }

    if (!slot)
        return false;

    // Register the drive on its correct bus.
    if (model == DriveModel::D2031 || model == DriveModel::D4040)
    {
        bool attached = false;

        if (model == DriveModel::D2031)
        {
            auto* d2031 = static_cast<D2031*>(slot.get());
            attached = d2031->attachIEEE488Bus(components_.ieee488Bus.get());
        }
        else
        {
            auto* d4040 = static_cast<D4040*>(slot.get());
            attached = d4040->attachIEEE488Bus(components_.ieee488Bus.get());
        }

        if (!attached)
        {
            components_.ieee488Bus->detachDevice(static_cast<IEEE488Bus::DeviceId>(deviceNum));
            slot.reset();
            return false;
        }
    }
    else
    {
        // Register IEC drives using the appropriate interface.
        if (model == DriveModel::D1541  || model == DriveModel::D1571 || model == DriveModel::D1581)
        {
            Drive* drive = slot.get();

            IECDevice* iecDevice = dynamic_cast<IECDevice*>(drive);

            if (!iecDevice || !components_.iecBus->registerDevice(deviceNum, static_cast<Peripheral*>(drive), iecDevice))
            {
                slot.reset();
                return false;
            }
        }

        // Synchronize IEC devices only.
        for (int dev = 8; dev <= 11; ++dev)
        {
            Drive* existing = components_.drives[dev].get();

            if (!existing)
                continue;

            if (auto* iecSync = dynamic_cast<IECDriveSync*>(existing))
                iecSync->forceSyncIEC();
        }

        // Preserve deferred IEC bus priming.
        if (requestBusPrime_)
            requestBusPrime_();
    }

    return true;
}

void MediaManager::tapePlay()
{
    if (components_.cass)
        components_.cass->play();
}

void MediaManager::tapeStop()
{
    if (components_.cass)
        components_.cass->stop();
}

void MediaManager::tapeRewind()
{
    if (components_.cass)
        components_.cass->rewind();
}

void MediaManager::tapeFastForward()
{
    if (components_.cass)
        components_.cass->fastForward();
}

void MediaManager::tapeEject()
{
    t64LoadPending_ = false;
    t64LoadDelay_ = 0;

    if (components_.cass)
    {
        components_.cass->stop();
        components_.cass->eject();
    }

    state_.tapeAttached = false;
    state_.tapePath.clear();
}

bool MediaManager::isTapePlaying() const
{
    return components_.cass->isPlayPressed();
}

bool MediaManager::isTapeMotorOn() const
{
    return components_.cass->motorOn();
}

uint64_t MediaManager::getTapePosition() const
{
    return components_.cass->getTapePosition();
}

uint64_t MediaManager::getTotalTapeCycles() const
{
    return components_.cass->getTotalTapeCycles();
}

std::optional<MediaError> MediaManager::applyBootAttachments()
{
    if (state_.cartAttached && !state_.cartPath.empty())
    {
        const std::string path = state_.cartPath;

        const MediaLoadResult result = attachCRTImage();

        if (!result.success)
        {
            // Prevent a dependent PRG from loading.
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;

            return MediaError{MediaType::Cartridge, path, result.error, MediaOperation::Load};
        }

        if (state_.cartAttached && state_.prgAttached && !state_.prgPath.empty())
        {
            const std::string prgPath = state_.prgPath;

            const MediaLoadResult prgResult = attachPRGImage(PRGLoadMode::KeepCartridge);

            if (!prgResult.success)
                return MediaError{MediaType::Program, prgPath, prgResult.error, MediaOperation::Load};
        }

        return std::nullopt;
    }

    if (state_.tapeAttached && !state_.tapePath.empty())
    {
        const std::string path = state_.tapePath;
        const std::string ext = lowerExt(path);

        const MediaLoadResult result = ext == ".t64" ? attachT64Image() : (attachRawTapeImage() ? MediaLoadResult::ok()
                    : MediaLoadResult::fail("Unable to load cassette image."));

        if (!result.success)
            return MediaError{MediaType::Tape, path, result.error, MediaOperation::Load};

        return std::nullopt;
    }

    if (state_.prgAttached && !state_.prgPath.empty())
    {
        const std::string path = state_.prgPath;
        const MediaLoadResult result = attachPRGImage(PRGLoadMode::Standalone);

        if (!result.success)
            return MediaError{MediaType::Program, path, result.error, MediaOperation::Load};
    }

    return std::nullopt;
}

std::optional<MediaError> MediaManager::tick()
{
    if (state_.prgAttached && !state_.prgLoaded && state_.prgDelay <= 0)
    {
        try
        {
            if (prgLoadMode_ == PRGLoadMode::KeepCartridge && !canLoadPRGWithCartridge())
                throw std::runtime_error("The current cartridge does not support " "the queued program load.");

            loadPrgIntoMem();
            state_.prgLoaded = true;
        }
        catch (const std::exception& e)
        {
            state_.prgAttached = false;
            state_.prgLoaded = false;
            state_.prgDelay = 0;

            return MediaError{MediaType::Program, state_.prgPath, e.what(), MediaOperation::Load};
        }
    }
    else if (state_.prgAttached && !state_.prgLoaded && state_.prgDelay > 0)
        --state_.prgDelay;

    if (t64LoadPending_)
    {
        if (t64LoadDelay_ > 0)
            --t64LoadDelay_;
        else
        {
            // Clear the request before attempting the load.
            t64LoadPending_ = false;
            t64LoadDelay_ = 0;

            if (!loadSelectedT64Entry())
            {
                return MediaError{MediaType::Tape, state_.tapePath, "Unable to load the selected T64 program "
                                  "into C64 memory.", MediaOperation::Load};
            }
        }
    }

    return std::nullopt;
}

void MediaManager::fillDriveStatusViews(std::vector<EmulatorUI::DriveStatusView>& out) const
{
    out.clear();

    for (int dev = 8; dev <= 11; ++dev)
    {
        EmulatorUI::DriveStatusView ds;
        ds.deviceNum = dev;

        Drive* drive = components_.drives[dev].get();
        if (!drive)
        {
            out.push_back(std::move(ds));
            continue;
        }

        ds.present = true;

        if (auto* ui = dynamic_cast<IDriveUiView*>(drive))
        {
            ds.modelName = ui->getDriveModelName();
            ds.diskInserted = ui->hasDiskInserted();
            ds.imagePath = ui->getMountedImagePath();
            ds.driveType = toUiDriveType(drive->getDriveModel());
        }
        else
        {
            ds.diskInserted = drive->isDiskLoaded();
            ds.imagePath = ds.diskInserted ? drive->getCurrentDiskPath() : std::string{};
        }

        //
        // Discover disk mechanisms through DriveHardware.
        //
        const auto hardware = drive->enumerateDriveHardware();

        for (const auto& component : hardware)
        {
            if (component.type != DriveHardwareType::Mechanism)
                continue;

            DriveMechanismDebugView debug;

            if (!drive->getHardwareMechanismDebug(component.id, debug))
                continue;

            EmulatorUI::DriveMechanismView mechanism;

            // Identification
            mechanism.mechanismId = debug.mechanismId;

            // Media
            mechanism.diskInserted = debug.diskInserted;
            mechanism.imagePath = debug.diskPath;

            // Motor
            mechanism.motorOn = debug.motorOn;

            // Head position
            mechanism.track = debug.track;
            mechanism.sector = debug.sector;

            ds.mechanisms.push_back(std::move(mechanism));
        }

        //
        // Compatibility fallback for drives that do not yet
        // expose mechanism-specific information.
        //
        if (ds.mechanisms.empty())
        {
            EmulatorUI::DriveMechanismView mechanism;

            mechanism.mechanismId = 0;
            mechanism.diskInserted = ds.diskInserted;
            mechanism.imagePath = ds.imagePath;

            ds.mechanisms.push_back(std::move(mechanism));
        }

        if (auto* pos = dynamic_cast<IDrivePositionView*>(drive))
        {
            ds.hasTrackSector = pos->hasTrackSector();
            if (ds.hasTrackSector)
            {
                ds.track = pos->getTrack();
                ds.sector = pos->getSector();
            }
        }

        // Supply legacy position information to drives
        // without mechanism-specific hardware reporting.
        if (hardware.empty() && !ds.mechanisms.empty())
        {
            auto& mechanism = ds.mechanisms.front();

            if (ds.hasTrackSector)
            {
                mechanism.track = ds.track;
                mechanism.sector = ds.sector;
            }

            mechanism.motorOn = drive->isMotorOn();
        }

        if (auto* ind = dynamic_cast<IDriveIndicatorView*>(drive))
        {
            std::vector<IDriveIndicatorView::Indicator> temp;
            ind->getDriveIndicators(temp);

            for (const auto& src : temp)
            {
                EmulatorUI::DriveLightView light;
                light.name = src.name;
                light.on = src.on;

                switch (src.color)
                {
                    case IDriveIndicatorView::DriveIndicatorColor::Green:
                        light.color = EmulatorUI::DriveLightColor::Green;
                        break;
                    case IDriveIndicatorView::DriveIndicatorColor::Red:
                        light.color = EmulatorUI::DriveLightColor::Red;
                        break;
                    case IDriveIndicatorView::DriveIndicatorColor::Yellow:
                        light.color = EmulatorUI::DriveLightColor::Yellow;
                        break;
                    case IDriveIndicatorView::DriveIndicatorColor::Amber:
                        light.color = EmulatorUI::DriveLightColor::Amber;
                        break;
                }

                ds.lights.push_back(std::move(light));
            }
        }

        out.push_back(std::move(ds));
    }
}

bool MediaManager::loadPrgImage()
{
    std::ifstream prgFile(state_.prgPath, std::ios::binary | std::ios::ate);
    if (!prgFile) return false;

    std::streamsize size = prgFile.tellg();
    if (size < 3) return false;

    prgFile.seekg(0);
    prgImage_.resize(static_cast<size_t>(size));
    prgFile.read(reinterpret_cast<char*>(prgImage_.data()), size);

    return static_cast<bool>(prgFile);
}

void MediaManager::loadPrgIntoMem()
{
    size_t pos = 0;

    // Skip the .P00 header if present ("C64File")
    if (prgImage_.size() >= 26 && std::memcmp(prgImage_.data(), "C64File", 7) == 0)
        pos = 26;

    if (pos + 2 > prgImage_.size())
        throw std::runtime_error("PRG/P00 image is too small.");

    const uint16_t loadAddr = prgImage_[pos] | (prgImage_[pos + 1] << 8);
    pos += 2;

    const size_t programData = prgImage_.size() - pos;
    const uint32_t endProgramData = static_cast<uint32_t>(loadAddr) + static_cast<uint32_t>(programData);

    if (endProgramData > 0x10000)
        throw std::runtime_error("Error: Program is too large for 64k RAM!");

    for (size_t i = 0; i < programData; ++i)
    {
        const uint16_t address = loadAddr + static_cast<uint16_t>(i);

        if (prgLoadMode_ == PRGLoadMode::KeepCartridge)
            components_.bus->write(address, prgImage_[pos + i]);
        else
            components_.bus->writeDirect(address, prgImage_[pos + i]);
    }

    // Initialize the KERNAL end-of-load address.
    // Required by some compressed and self-extracting PRGs.
    components_.bus->writeDirect(0xAE, static_cast<uint8_t>(endProgramData & 0xFF));
    components_.bus->writeDirect(0xAF, static_cast<uint8_t>((endProgramData >> 8) & 0xFF));

    if (loadAddr == BASIC_PRG_START)
    {
        if (endProgramData > 0xFFFFu)
            throw std::runtime_error("BASIC program end address exceeds memory.");

        const uint16_t basicEnd = static_cast<uint16_t>(endProgramData);

        components_.bus->writeDirect(TXTAB,     loadAddr & 0xFF);
        components_.bus->writeDirect(TXTAB + 1, (loadAddr >> 8));
        components_.bus->writeDirect(VARTAB,     basicEnd & 0xFF);
        components_.bus->writeDirect(VARTAB + 1, (basicEnd >> 8));
        components_.bus->writeDirect(ARYTAB,     basicEnd & 0xFF);
        components_.bus->writeDirect(ARYTAB + 1, (basicEnd >> 8));
        components_.bus->writeDirect(STREND,     basicEnd & 0xFF);
        components_.bus->writeDirect(STREND + 1, (basicEnd >> 8));

        const uint8_t runKeys[4] = { 0x52, 0x55, 0x4E, 0x0D };
        components_.bus->writeDirect(0xC6, 4);
        for (int i = 0; i < 4; ++i)
            components_.bus->writeDirect(0x0277 + i, runKeys[i]);
    }
}

void MediaManager::recreateCartridge()
{
    if (!components_.cart)
        return;

   components_.cart->clear();

    // Reattach all host/system pointers in case reset/load expects them.
    components_.cart->attachHostInstance(host_);
    components_.cart->attachCPUInstance(components_.cpu.get());
    components_.cart->attachTraceManagerInstance(&components_.debug->trace());
    components_.cart->attachVicInstance(components_.vic.get());

    // Reattach the same cartridge object everywhere else.
    components_.bus->attachCartridgeInstance(components_.cart.get());
    components_.pla->attachCartridgeInstance(components_.cart.get());
    components_.debug->backend().attachCartridgeInstance(components_.cart.get());
}

UiCommand::DriveType MediaManager::toUiDriveType(DriveModel model) const
{
    switch (model)
    {
        case DriveModel::D1541:
            return UiCommand::DriveType::D1541;

        case DriveModel::D1571:
            return UiCommand::DriveType::D1571;

        case DriveModel::D1581:
            return UiCommand::DriveType::D1581;

        case DriveModel::D2031:
            return UiCommand::DriveType::D2031;

        case DriveModel::D4040:
            return UiCommand::DriveType::D4040;

        case DriveModel::None:
        default:
            return UiCommand::DriveType::None;
    }
}

DiskFormat MediaManager::diskFormatForDriveModel(DriveModel model)
{
    switch (model)
    {
        case DriveModel::D1541:
            return DiskFormat::D64;

        case DriveModel::D1571:
            return DiskFormat::D71;

        case DriveModel::D1581:
            return DiskFormat::D81;

        case DriveModel::D2031:
        case DriveModel::D4040:
            return DiskFormat::D64;

        case DriveModel::None:
        default:
            return DiskFormat::Unknown;
    }
}

MediaLoadResult MediaManager::flushAndSaveMedia()
{
    std::string errors;

    for (int dev = 8; dev <= 11; ++dev)
    {
        Drive* drive = components_.drives[dev].get();

        if (!drive)
            continue;

        // Attempt every drive, even if an earlier save failed.
        if (!drive->tryFlushAndSaveDisk())
        {
            std::cerr
                << "[MediaManager] Failed to save disk data " << "for drive " << dev << ".\n";

            errors += "Failed to save disk data for drive " + std::to_string(dev) + ".\n";
        }
    }

    if (!errors.empty())
        return MediaLoadResult::fail(errors);

    return MediaLoadResult::ok();
}

void MediaManager::checkRequiredROM(ROMType type, const std::string& path, std::string& missing) const
{
    const auto& definition = ROMManager::getROMDefinition(type);

    if (ROMManager::validateROMFile(path, definition.acceptedSizes))
        return;

    missing += "- ";
    missing += definition.name;
    missing += " ROM (";

    bool first = true;

    for (const auto size : definition.acceptedSizes)
    {
        if (!first)
            missing += " or ";

        missing += std::to_string(size);
        first = false;
    }

    missing += " bytes)\n";
}

MediaLoadResult MediaManager::validateDriveROMs(DriveModel model) const
{
    std::string missing;

    switch (model)
    {
        case DriveModel::D1541:
            checkRequiredROM(ROMType::D1541Lo, D1541LoROM_, missing);
            checkRequiredROM(ROMType::D1541Hi, D1541HiROM_, missing);
            break;

        case DriveModel::D1571:
            checkRequiredROM(ROMType::D1571, D1571ROM_, missing);
            break;

        case DriveModel::D1581:
            checkRequiredROM(ROMType::D1581, D1581ROM_, missing);
            break;

        case DriveModel::D2031:
            checkRequiredROM(ROMType::D2031Lo, D2031LoROM_, missing);
            checkRequiredROM(ROMType::D2031Hi, D2031HiROM_, missing);
            break;

        case DriveModel::D4040:
            checkRequiredROM(ROMType::D4040FDC, D4040FDCROM_, missing);
            checkRequiredROM(ROMType::D4040Lo, D4040LoROM_, missing);
            checkRequiredROM(ROMType::D4040Hi1, D4040HiROM1_, missing);
            checkRequiredROM(ROMType::D4040Hi2, D4040HiROM2_, missing);
            break;

        case DriveModel::None:
        default:
            return MediaLoadResult::fail("Invalid drive model.");
    }

    if (!missing.empty())
    {
        return MediaLoadResult::romRequired(
            "Required drive ROMs are missing or invalid:\n\n" +
            missing +
            "\nInstall the required firmware using "
            "System > ROM Manager, then retry the operation.");
    }

    return MediaLoadResult::ok();
}

MediaLoadResult MediaManager::validatePrinterROMs() const
{
    std::string missing;

    checkRequiredROM(
        ROMType::MPS803,
        MPS803ROM_,
        missing);

    if (!missing.empty())
    {
        return MediaLoadResult::romRequired(
            "Required printer ROMs are missing or invalid:\n\n" +
            missing +
            "\nInstall the required firmware using "
            "System > ROM Manager, then retry the operation.");
    }

    return MediaLoadResult::ok();
}
