// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Drive/D2031.h"

D2031::D2031(int deviceNumber, const std::string& loRom, const std::string& hiRom)
{
    setDeviceNumber(deviceNumber);

    d2031mem.attachPeripheralInstance(this);
    d2031Bus.attachMemoryInstance(&d2031mem);
    driveCPU.attachCPUBusInstance(&d2031Bus);

    // Enable cycle-based CPU execution for accurate drive timing.
    driveCPU.setUseMicroOps(true);

    driveCPU.attachExecutionHistoryInstance(&executionHistory);

    // Disabled by default to minimize overhead.
    executionHistory.setEnabled(false);

    driveCPU.attachIRQLineInstance(&IRQ);

    if (!d2031mem.initialize(loRom, hiRom))
        throw std::runtime_error("Unable to start drive, ROM not loaded!\n");

    ieee488Device.setBusChangeCallback([this](const IEEE488Bus::BusState& oldState, const IEEE488Bus::BusState& newState)
    {
        onIEEE488BusChanged(oldState, newState);
    });

    reset();
}

D2031::~D2031()
{
    ieee488Device.detachBus();
}

void D2031::reset()
{
    motorOn                     = false;

    // Disk
    currentTrack                = 17;
    currentSector               = 0;
    densityCode                 = 3;
    halfTrackPos                = currentTrack * 2;

    gcrPos                      = 0;
    gcrBitCounter               = 0;
    gcrDirty                    = true;
    lastHeaderTrack             = 0;
    lastHeaderSector            = 0;
    haveLastHeader              = false;
    diskWriteGate               = false;
    pendingWritePos             = 0;
    pendingWritePosValid        = false;
    trackModifiedByWrite        = false;
    lastHeaderPos               = 0;
    lastHeaderValid             = false;
    readSyncRun                 = 0;
    readAfterSync               = false;
    lastRomHeaderTrack          = 0;
    lastRomHeaderSector         = 0;
    lastRomHeaderValid          = false;
    lastRomHeaderPos            = 0;
    lastRomHeaderCycle          = 0;
    writeSyncRun                = 0;
    writeAfterSync              = false;
    writeGapRun                 = 0;

    // UI activity
    uiTrack                     = currentTrack;
    uiSector                    = currentSector;
    uiLedWasOn                  = false;

    readGcrHeaderProbe.clear();
    writeGcrBuffer.clear();
    gcrTrack.clear();
    gcrSectorAtPos.clear();
    gcrWrittenMask.clear();

    invalidateRawGcrCache();

    d2031mem.reset();
    driveCPU.reset();

    executionHistory.clear();

    updateIRQ();
}

void D2031::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("D231");
    wrtr.writeU32(2); // Version
    wrtr.writeU8(static_cast<uint8_t>(deviceNumber));

    wrtr.writeBool(diskLoaded);
    wrtr.writeBool(diskWriteProtected);
    wrtr.writeString(loadedDiskName);

    wrtr.writeBool(motorOn);
    wrtr.writeU8(currentTrack);
    wrtr.writeU8(currentSector);
    wrtr.writeU8(densityCode);
    wrtr.writeI32(halfTrackPos);
    wrtr.writeI32(gcrBitCounter);
    wrtr.writeU32(static_cast<uint32_t>(gcrPos));

    // UI state
    wrtr.writeU8(uiTrack);
    wrtr.writeU8(uiSector);

    // Mechanical state
    wrtr.writeBool(diskWriteGate);
    wrtr.writeU32(static_cast<uint32_t>(pendingWritePos));
    wrtr.writeBool(pendingWritePosValid);
    wrtr.writeBool(trackModifiedByWrite);

    wrtr.writeBool(gcrDirty);
    wrtr.writeBool(haveLastHeader);
    wrtr.writeU8(lastHeaderTrack);
    wrtr.writeU8(lastHeaderSector);
    wrtr.writeU32(static_cast<uint32_t>(lastHeaderPos));
    wrtr.writeBool(lastHeaderValid);

    wrtr.writeI32(readSyncRun);
    wrtr.writeBool(readAfterSync);

    wrtr.writeI32(writeSyncRun);
    wrtr.writeBool(writeAfterSync);
    wrtr.writeI32(writeGapRun);

    // Header detection
    wrtr.writeU8(lastRomHeaderTrack);
    wrtr.writeU8(lastRomHeaderSector);
    wrtr.writeBool(lastRomHeaderValid);
    wrtr.writeU32(static_cast<uint32_t>(lastRomHeaderPos));
    wrtr.writeU32(static_cast<uint32_t>(lastRomHeaderCycle & 0xFFFFFFFFULL));
    wrtr.writeU32(static_cast<uint32_t>(lastRomHeaderCycle >> 32));

    // CPU state
    driveCPU.saveStatePayload(wrtr);
    driveCPU.saveStateExtendedPayload(wrtr);

    // Version 2: Preserve in-progress CPU execution.
    driveCPU.saveMicroOpState(wrtr);

    d2031mem.saveState(wrtr);
    d2031mem.getVIA1().saveState(wrtr);
    d2031mem.getVIA2().saveState(wrtr);

    // Live GCR track data
    wrtr.writeVectorU8(gcrTrack.getTrackData());
    wrtr.writeVectorU8(gcrTrack.getSyncMap());
    wrtr.writeVectorU8(gcrTrack.getSpeedZones());
    wrtr.writeVectorU8(gcrSectorAtPos);
    wrtr.writeVectorU8(gcrWrittenMask);

    // Partial read/write buffers
    wrtr.writeVectorU8(readGcrHeaderProbe);
    wrtr.writeVectorU8(writeGcrBuffer);

    // Cached sector-backed GCR tracks
    for (size_t t = 0; t < rawGcrTrackCache.size(); ++t)
    {
        wrtr.writeBool(rawGcrTrackValid[t]);
        wrtr.writeBool(rawGcrTrackDirty[t]);

        wrtr.writeVectorU8(rawGcrTrackCache[t]);
        wrtr.writeVectorU8(rawGcrSyncCache[t]);
        wrtr.writeVectorU8(rawGcrSectorCache[t]);
    }

    wrtr.endChunk();
}

bool D2031::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "D231", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    uint32_t ver = 0;
    if (!rdr.readU32(ver))                                  { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1 && ver != 2)                               { rdr.exitChunkPayload(chunk); return false; }

    uint8_t dev = 0;
    if (!rdr.readU8(dev))                                   { rdr.exitChunkPayload(chunk); return false; }

    setDeviceNumber(static_cast<int>(dev));

    bool savedDiskLoaded = false;
    bool savedWriteProtected = false;
    std::string savedDiskName;

    if (!rdr.readBool(savedDiskLoaded))                     { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(savedWriteProtected))                 { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readString(savedDiskName))                     { rdr.exitChunkPayload(chunk); return false; }

    // ============================================================
    // Restore mounted disk without performing a media-change flush
    // ============================================================

    if (savedDiskLoaded)
    {
        if (savedDiskName.empty())
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        auto restoredImage = DiskFactory::create(savedDiskName);

        if (!restoredImage || !restoredImage->loadDisk(savedDiskName))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        // The replacement image has loaded successfully.
        // Preserve pending changes to the existing disk.
        if (!tryFlushAndSaveDisk())
        {
            std::cerr
                << "[D2031] Cannot restore disk state: "
                   "unsaved disk changes remain.\n";

            rdr.exitChunkPayload(chunk);
            return false;
        }

        // Replace the mounted image without resetting the drive CPU.
        diskImage = std::move(restoredImage);

        diskLoaded = true;
        diskWriteProtected = savedWriteProtected;
        loadedDiskName = savedDiskName;
    }
    else
    {
        // The snapshot had no mounted disk.
        // Save pending changes before removing the current image.
        if (!tryFlushAndSaveDisk())
        {
            std::cerr
                << "[D2031] Cannot restore diskless state: "
                   "unsaved disk changes remain.\n";

            rdr.exitChunkPayload(chunk);
            return false;
        }

        diskImage.reset();

        diskLoaded = false;
        diskWriteProtected = false;
        loadedDiskName.clear();
    }

    if (!rdr.readBool(motorOn))                             { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(currentTrack))                          { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(currentSector))                         { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(densityCode))                           { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readI32(halfTrackPos))                         { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readI32(gcrBitCounter))                        { rdr.exitChunkPayload(chunk); return false; }

    uint32_t savedGcrPos = 0;

    if (!rdr.readU32(savedGcrPos))                          { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readU8(uiTrack))                               { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(uiSector))                              { rdr.exitChunkPayload(chunk); return false; }

    uint32_t savedWritePos = 0;
    uint32_t savedHeaderPos = 0;
    uint32_t savedRomHeaderPos = 0;
    uint32_t romCycleLo = 0;
    uint32_t romCycleHi = 0;

    auto readMechanicalState = [&]() -> bool
    {
        if (!rdr.readBool(diskWriteGate)) return false;
        if (!rdr.readU32(savedWritePos)) return false;
        if (!rdr.readBool(pendingWritePosValid)) return false;
        if (!rdr.readBool(trackModifiedByWrite)) return false;

        if (!rdr.readBool(gcrDirty)) return false;
        if (!rdr.readBool(haveLastHeader)) return false;
        if (!rdr.readU8(lastHeaderTrack)) return false;
        if (!rdr.readU8(lastHeaderSector)) return false;
        if (!rdr.readU32(savedHeaderPos)) return false;
        if (!rdr.readBool(lastHeaderValid)) return false;

        if (!rdr.readI32(readSyncRun)) return false;
        if (!rdr.readBool(readAfterSync)) return false;

        if (!rdr.readI32(writeSyncRun)) return false;
        if (!rdr.readBool(writeAfterSync)) return false;
        if (!rdr.readI32(writeGapRun)) return false;

        if (!rdr.readU8(lastRomHeaderTrack)) return false;
        if (!rdr.readU8(lastRomHeaderSector)) return false;
        if (!rdr.readBool(lastRomHeaderValid)) return false;
        if (!rdr.readU32(savedRomHeaderPos)) return false;

        if (!rdr.readU32(romCycleLo)) return false;
        if (!rdr.readU32(romCycleHi)) return false;

        return true;
    };

    if (!readMechanicalState())                             { rdr.exitChunkPayload(chunk); return false; }

    pendingWritePos = static_cast<size_t>(savedWritePos);
    lastHeaderPos = static_cast<size_t>(savedHeaderPos);
    lastRomHeaderPos = static_cast<size_t>(savedRomHeaderPos);

    lastRomHeaderCycle = (static_cast<uint64_t>(romCycleHi) << 32) | romCycleLo;

    if (!driveCPU.loadStatePayload(rdr))                    { rdr.exitChunkPayload(chunk); return false; }
    if (!driveCPU.loadStateExtendedPayload(chunk, rdr))     { rdr.exitChunkPayload(chunk); return false; }

    // Version 2: Restore in-progress CPU execution.
    if (ver >= 2)
        if (!driveCPU.loadMicroOpState(rdr))                { rdr.exitChunkPayload(chunk); return false; }

    if (!d2031mem.loadState(rdr))                           { rdr.exitChunkPayload(chunk); return false; }
    if (!d2031mem.getVIA1().loadState(rdr))                 { rdr.exitChunkPayload(chunk); return false; }
    if (!d2031mem.getVIA2().loadState(rdr))                 { rdr.exitChunkPayload(chunk); return false; }

    std::vector<uint8_t> savedTrackData;
    std::vector<uint8_t> savedSyncMap;
    std::vector<uint8_t> savedSpeedZones;

    auto readGCRState = [&]() -> bool
    {
        if (!rdr.readVectorU8(savedTrackData))
            return false;

        if (!rdr.readVectorU8(savedSyncMap))
            return false;

        if (!rdr.readVectorU8(savedSpeedZones))
            return false;

        if (!rdr.readVectorU8(gcrSectorAtPos))
            return false;

        if (!rdr.readVectorU8(gcrWrittenMask))
            return false;

        if (!rdr.readVectorU8(readGcrHeaderProbe))
            return false;

        if (!rdr.readVectorU8(writeGcrBuffer))
            return false;

        for (size_t t = 0; t < rawGcrTrackCache.size(); ++t)
        {
            if (!rdr.readBool(rawGcrTrackValid[t]))
                return false;

            if (!rdr.readBool(rawGcrTrackDirty[t]))
                return false;

            if (!rdr.readVectorU8(rawGcrTrackCache[t]))
                return false;

            if (!rdr.readVectorU8(rawGcrSyncCache[t]))
                return false;

            if (!rdr.readVectorU8(rawGcrSectorCache[t]))
                return false;
        }

        return true;
    };

    if (!readGCRState())                                        { rdr.exitChunkPayload(chunk); return false; }

    gcrTrack.setTrackData(savedTrackData);
    gcrTrack.getSyncMap() = std::move(savedSyncMap);
    gcrTrack.setSpeedZones(savedSpeedZones);


    // ============================================================
    // Restore and validate live GCR state
    // ============================================================

    // The live GCR track and modified track caches have already
    // been restored from the save state.
    // Do NOT invalidate or rebuild them here.

    const size_t trackSize = gcrTrack.size();

    // Restore the saved rotational position.
    gcrPos = static_cast<size_t>(savedGcrPos);

    if (trackSize != 0)
    {
        // Validate the restored GCR track metadata.
        const bool invalidSyncMap = gcrTrack.getSyncMap().size() != trackSize;
        const bool invalidSectorMap = gcrSectorAtPos.size() != trackSize;
        const bool invalidWriteMask = !gcrWrittenMask.empty() && gcrWrittenMask.size() != trackSize;
        const bool invalidSpeedZones = !savedSpeedZones.empty() && savedSpeedZones.size() != trackSize;

        if (invalidSyncMap || invalidSectorMap || invalidWriteMask || invalidSpeedZones)
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        // Keep rotational and write positions within track bounds.
        gcrPos %= trackSize;
        pendingWritePos %= trackSize;
    }
    else
    {
        // No active GCR track.
        gcrPos = 0;
        pendingWritePos = 0;
        pendingWritePosValid = false;

        // Force regeneration when media is available.
        gcrDirty = true;
    }

    // ============================================================
    // Finish reading the save-state chunk
    // ============================================================

    rdr.exitChunkPayload(chunk);

    // ============================================================
    // Restore VIA1 IEEE-488 bus outputs
    // ============================================================

    // Synchronize IEEE-488 outputs using the restored VIA registers.
    d2031mem.getVIA1().synchronizeIEEE488Outputs();

    // ============================================================
    // Restore drive interrupt state
    // ============================================================

    updateIRQ();

    // ============================================================
    // Restore drive UI state
    // ============================================================

    uiLedWasOn = d2031mem.getVIA2().isLedOn();

    // Finalize CPU restoration while preserving
    // the restored micro-operation execution context.
    driveCPU.postLoadState();

    return true;
}

void D2031::tick(uint32_t cycles)
{
    int32_t remaining = static_cast<int32_t>(cycles);

    while (remaining > 0)
    {
        if (checkBreakpoint())
            return;

        const uint32_t dc = executeCPUCycle();

        remaining -= static_cast<int32_t>(dc);
    }
}

void D2031::updateIRQ()
{
    const bool via1IRQ = d2031mem.getVIA1().checkIRQActive();
    const bool via2IRQ = d2031mem.getVIA2().checkIRQActive();

    const bool any = via1IRQ || via2IRQ;

    if (any)
        IRQ.raiseIRQ(IRQLine::D2031_IRQ);
    else
        IRQ.clearIRQ(IRQLine::D2031_IRQ);
}

bool D2031::attachIEEE488Bus(IEEE488Bus* bus)
{
    if (!bus)
        return false;

    const auto id = static_cast<IEEE488Bus::DeviceId>(getDeviceNumber());

    if (!ieee488Device.attachBus(bus, id))
        return false;

    if (!bus->registerDrive(id, this))
    {
        ieee488Device.detachBus();
        return false;
    }

    d2031mem.getVIA1().synchronizeIEEE488Outputs();

    return true;
}

void D2031::onIEEE488BusChanged(const IEEE488Bus::BusState& oldState, const IEEE488Bus::BusState& newState)
{
    d2031mem.getVIA1().setIEEE488Inputs(oldState, newState);
}

void D2031::setDiskWriteGate(bool enabled)
{
    if (diskWriteGate == enabled)
        return;

    diskWriteGate = enabled;

    if (!enabled)
    {
        rebuildSyncMapForCurrentTrack();
        saveCurrentRawTrackToCache();

        writeGcrBuffer.clear();
        haveLastHeader = false;

        writeSyncRun = 0;
        writeAfterSync = false;
        writeGapRun = 0;

        pendingWritePos = 0;
        pendingWritePosValid = false;
    }
}

void D2031::onVIA2PortARead(uint8_t value)
{
    readGcrHeaderProbe.push_back(value);

    constexpr size_t HEADER_GCR_SIZE = 10;

    if (readGcrHeaderProbe.size() < HEADER_GCR_SIZE)
        return;

    while (readGcrHeaderProbe.size() > HEADER_GCR_SIZE)
        readGcrHeaderProbe.erase(readGcrHeaderProbe.begin());

    std::vector<uint8_t> raw;
    raw.reserve(8);

    if (!gcrCodec.decodeBytes(readGcrHeaderProbe.data(), HEADER_GCR_SIZE, raw))
        return;

    if (raw.size() != 8 || raw[0] != 0x08)
        return;

    const uint8_t sector = raw[2];
    const uint8_t track  = raw[3];
    const uint8_t id2    = raw[4];
    const uint8_t id1    = raw[5];

    const uint8_t expectedChecksum = static_cast<uint8_t>(sector ^ track ^ id2 ^ id1);

    if (raw[1] != expectedChecksum)
        return;

    if (track < 1 || track > 35)
        return;

    if (sector >= gcrCodec.sectorsPerTrack1541(track))
        return;

    lastRomHeaderTrack = track;
    lastRomHeaderSector = sector;
    lastRomHeaderValid = true;
    lastRomHeaderPos = gcrPos;
    lastRomHeaderCycle = 0;
}

void D2031::onVIA2PortAWrite(uint8_t value, uint8_t ddrA)
{
    // VIA2 Port A already retains the output byte.
    //
    // Do not write directly to the GCR track here.
    // The rotating disk mechanism records the current
    // VIA output latch during each write-byte interval.

    (void)value;
    (void)ddrA;
}

void D2031::onStepperPhaseChange(uint8_t oldPhase, uint8_t newPhase)
{
    const int oldIdx = stepIndex(oldPhase);
    const int newIdx = stepIndex(newPhase);

    if (oldIdx == newIdx)
        return;

    const int delta = (newIdx - oldIdx + 8) & 7;

    int step = 0;

    if (delta == 2)
        step = +1;
    else if (delta == 6)
        step = -1;
    else
        return;

    int maxHalfTrack = 34 * 2;

    if (diskImage && diskImage->supportsRawTracks())
    {
        const size_t trackCount = diskImage->getHalfTrackCount();

        if (trackCount > 0)
            maxHalfTrack = static_cast<int>(trackCount) - 1;
    }

    const int nextHalfTrack = std::clamp(halfTrackPos + step, 0, maxHalfTrack);

    // No movement at the mechanical stop.
    if (nextHalfTrack == halfTrackPos)
        return;

    // Save the old track before changing position.
    saveCurrentRawTrackToCache();

    // Do not carry the old live-track write state
    // into the newly selected track.
    trackModifiedByWrite = false;
    pendingWritePos = 0;
    pendingWritePosValid = false;

    halfTrackPos = nextHalfTrack;
    currentTrack = static_cast<uint8_t>(halfTrackPos / 2);

    uiTrack = currentTrack;
    uiSector = currentSector;

    gcrDirty = true;
}

void D2031::setDensityCode(uint8_t code)
{
    code &= 0x03;
    if (densityCode != code) densityCode = code;
}

void D2031::getDriveIndicators(std::vector<Indicator>& out) const
{
    out.clear();

    Indicator act;
    act.name = "ACT";
    act.on = d2031mem.getVIA2().isLedOn();
    act.color = IDriveIndicatorView::DriveIndicatorColor::Red;

    out.push_back(std::move(act));
}

void D2031::loadDisk(const std::string& path)
{
    // Prepare the replacement image without disturbing
    // the currently mounted disk.
    auto img = DiskFactory::create(path);

    if (!img || !img->loadDisk(path))
    {
        std::cerr
            << "[D2031] Failed to load disk image: "
            << path << '\n';

        lastError = DriveError::NO_DISK;
        return;
    }

    // Save pending changes to the existing disk.
    // Preserve the mounted disk if saving fails.
    if (!tryFlushAndSaveDisk())
    {
        std::cerr
            << "[D2031] Cannot replace disk: "
               "unsaved changes remain.\n";

        return;
    }

    // The replacement is valid and the old disk is safe.
    resetForMediaChange();

    // Install the replacement image.
    diskImage = std::move(img);

    diskWriteProtected = diskImage->isWriteProtected();
    diskLoaded = true;

    invalidateRawGcrCache();

    loadedDiskName = path;
    status = DriveStatus::READY;
    lastError = DriveError::NONE;

    // Rebuild the media stream for the new disk.
    gcrDirty = true;
    gcrPos = 0;
    gcrBitCounter = 0;

    gcrTrack.clear();
    gcrTrack.getSyncMap().clear();
    gcrSectorAtPos.clear();

    d2031mem.getVIA2().clearMechBytePending();
}

void D2031::unloadDisk()
{
    // Attempt to save pending disk changes before ejecting.
    // If saving fails, preserve the mounted disk and its data.
    if (!tryFlushAndSaveDisk())
    {
        std::cerr
            << "[D2031] Cannot eject disk: "
               "unsaved changes remain.\n";

        return;
    }

    // Remove the disk image.
    diskImage.reset();
    loadedDiskName.clear();

    // Reset media stream state.
    gcrPos = 0;
    gcrBitCounter = 0;

    gcrTrack.clear();
    gcrTrack.getSyncMap().clear();
    gcrSectorAtPos.clear();

    writeGcrBuffer.clear();
    gcrWrittenMask.clear();

    // Reset write state.
    diskWriteGate        = false;
    pendingWritePos      = 0;
    pendingWritePosValid = false;
    trackModifiedByWrite = false;

    invalidateRawGcrCache();

    // Reset disk state.
    diskLoaded         = false;
    diskWriteProtected = false;

    // Return the mechanism to your existing default position.
    currentTrack = 17;
    currentSector = 0;
    halfTrackPos = currentTrack * 2;

    // UI state.
    uiTrack = currentTrack;
    uiSector = currentSector;
    uiLedWasOn = false;

    // Drive status.
    lastError = DriveError::NONE;
    status = DriveStatus::IDLE;

    // Clear header information.
    lastHeaderTrack = 0;
    lastHeaderSector = 0;
    haveLastHeader = false;

    // Clear any pending mechanical read data.
    d2031mem.getVIA2().clearMechBytePending();
}

void D2031::startMotor()
{
    motorOn = true;
}

void D2031::stopMotor()
{
    // Preserve the current raw track before stopping.
    if (diskLoaded && diskImage)
        saveCurrentRawTrackToCache();

    motorOn = false;
}

bool D2031::tryFlushAndSaveDisk()
{
    if (!diskImage)
        return true;

    // Flush pending GCR changes into the disk image.
    if (diskImage->supportsRawTracks())
    {
        saveCurrentRawTrackToCache();

        // A pending modification indicates that
        // the raw-track write failed.
        if (trackModifiedByWrite)
        {
            std::cout << "[D2031] Failed to flush raw GCR track.\n";
            return false;
        }
    }
    else if (diskImage->supportsSectorAccess())
    {
        flushAllDirtyRawTracksToImage();

        // Ensure every modified track was successfully
        // decoded and written back to the disk image.
        for (bool dirty : rawGcrTrackDirty)
        {
            if (dirty)
            {
                std::cout
                    << "[D2031] Failed to flush GCR track to disk image.\n";
                return false;
            }
        }
    }

    // No changes need saving.
    if (!diskImage->isDirty())
        return true;

    if (loadedDiskName.empty())
    {
        std::cout
            << "[D2031] Cannot save modified disk: no filename.\n";
        return false;
    }

    // Persist modified disk data.
    if (!diskImage->saveDisk(loadedDiskName))
    {
        std::cout << "[D2031] Failed to save disk: "
                  << loadedDiskName << "\n";
        return false;
    }

    // Clear the dirty flag only after a successful save.
    diskImage->clearDirty();

    return true;
}

void D2031::flushAndSaveDisk()
{
    (void)tryFlushAndSaveDisk();
}

uint8_t D2031::getHardwareAddressBits() const
{
    const int device = getDeviceNumber();

    if (device < 8 || device > 11)
        return 0;

    return static_cast<uint8_t>(device - 8);
}

bool D2031::gcrTick()
{
    // Rebuild the current GCR track when necessary.
    if (gcrDirty)
    {
        const size_t oldPos = gcrPos;

        loadCurrentRawTrackFromCacheOrBuild();

        gcrDirty = false;

        if (!gcrTrack.empty())
            gcrPos = oldPos % gcrTrack.size();
        else
            gcrPos = 0;
    }

    if (gcrTrack.empty())
        return false;

    // Ensure the synchronization map matches the track.
    if (gcrTrack.getSyncMap().size() != gcrTrack.size())
        gcrTrack.getSyncMap().assign(gcrTrack.size(), 0);

    // Ensure sector metadata matches the current track.
    if (gcrSectorAtPos.size() != gcrTrack.size())
        gcrSectorAtPos.assign(gcrTrack.size(), currentSector);

    const size_t pos = gcrPos;

    const uint8_t gcrByte = gcrTrack.getTrackData()[pos];
    const bool syncHigh = (gcrTrack.getSyncMap()[pos] != 0);
    const uint8_t sectorNow = gcrSectorAtPos[pos];

    // Sector-backed images use generated sector tags.
    // Raw G64/NIB images determine sectors from decoded headers.
    if (diskImage && diskImage->supportsSectorAccess())
        currentSector = sectorNow;

    // Sample the disk header when not writing.
    if (!diskWriteGate)
        sampleHeaderAtCurrentPosition(pos);

    // Advance rotational position.
    gcrPos = (gcrPos + 1) % gcrTrack.size();

    // Writing: record the VIA2 output latch at each
    // rotational disk-byte interval.
    if (diskWriteGate && motorOn && diskLoaded && diskImage && !diskWriteProtected)
    {
        const uint8_t value = d2031mem.getVIA2().getDiskWriteLatch();

        // Record the byte at the current disk position.
        gcrTrack.getTrackData()[pos] = value;

        // Mark this byte position as physically written.
        if (gcrWrittenMask.size() == gcrTrack.size())
            gcrWrittenMask[pos] = 1;

        trackModifiedByWrite = true;

        // Record the byte in the GCR write stream.
        acceptGCRWriteByte(value);

        // Signal the ROM that the byte interval has completed.
        d2031mem.getVIA2().pulseWriteByteReady();

        return true;
    }

    // Reading: deliver the current GCR byte and sync state
    // to the D2031's mechanical VIA.
    d2031mem.getVIA2().diskByteFromMedia(gcrByte, syncHigh);

    return true;
}

void D2031::acceptGCRWriteByte(uint8_t value)
{
    writeGcrBuffer.push_back(value);

    // Keep bounded so noise does not grow forever.
    if (writeGcrBuffer.size() > 4096)
        writeGcrBuffer.erase(writeGcrBuffer.begin(), writeGcrBuffer.begin() + 1024);
}

void D2031::rebuildSyncMapForCurrentTrack()
{
    gcrTrack.rebuildSyncMap();
}

void D2031::loadCurrentRawTrackFromCacheOrBuild()
{
    pendingWritePos = 0;
    pendingWritePosValid = false;

    //
    // Generic raw-track media path (G64, NIB, etc.).
    //
    if (diskImage && diskImage->supportsRawTracks())
    {
        gcrTrack.clear();
        gcrSectorAtPos.clear();
        gcrWrittenMask.clear();

        const size_t trackIndex = static_cast<size_t>(halfTrackPos);

        if (!diskImage->hasRawTrack(trackIndex))
        {
            gcrPos = 0;
            d2031mem.getVIA2().clearMechBytePending();
            return;
        }

        if (!diskImage->readRawTrack(trackIndex, gcrTrack))
        {
            gcrPos = 0;
            d2031mem.getVIA2().clearMechBytePending();
            return;
        }

        if (gcrTrack.empty())
        {
            gcrPos = 0;
            d2031mem.getVIA2().clearMechBytePending();
            return;
        }

        //
        // Raw preservation formats do not provide a logical
        // sector-position map.
        //
        gcrSectorAtPos.assign(
            gcrTrack.size(),
            currentSector);

        gcrWrittenMask.assign(
            gcrTrack.size(),
            0);

        gcrPos %= gcrTrack.size();

        d2031mem.getVIA2().clearMechBytePending();

        return;
    }

    //
    // Sector-backed media path (D64, etc.).
    //
    if (currentTrack >= rawGcrTrackCache.size())
        return;

    if (rawGcrTrackValid[currentTrack])
    {
        gcrTrack.getTrackData() =
            rawGcrTrackCache[currentTrack];

        gcrTrack.getSyncMap() =
            rawGcrSyncCache[currentTrack];

        gcrSectorAtPos =
            rawGcrSectorCache[currentTrack];

        if (gcrWrittenMask.size() != gcrTrack.size())
        {
            gcrWrittenMask.assign(
                gcrTrack.size(),
                0);
        }

        if (!gcrTrack.empty())
            gcrPos %= gcrTrack.size();
        else
            gcrPos = 0;

        d2031mem.getVIA2().clearMechBytePending();

        return;
    }

    //
    // Build a GCR track from the sector image.
    //
    rebuildGCRTrackStream();

    rawGcrTrackCache[currentTrack] =
        gcrTrack.getTrackData();

    rawGcrSyncCache[currentTrack] =
        gcrTrack.getSyncMap();

    rawGcrSectorCache[currentTrack] =
        gcrSectorAtPos;

    rawGcrTrackValid[currentTrack] = true;
    rawGcrTrackDirty[currentTrack] = false;
}

void D2031::saveCurrentRawTrackToCache()
{
    if (!diskImage || gcrTrack.empty())
        return;

    // Native raw-track media (G64/NIB).
    if (diskImage->supportsRawTracks())
    {
        if (!trackModifiedByWrite)
            return;

        const size_t trackIndex = static_cast<size_t>(halfTrackPos);

        if (diskImage->writeRawTrack(trackIndex, gcrTrack))
            trackModifiedByWrite = false;

        return;
    }

    // Sector-backed media (D64).
    if (currentTrack >= rawGcrTrackCache.size())
        return;

    rawGcrTrackCache[currentTrack] = gcrTrack.getTrackData();
    rawGcrSyncCache[currentTrack] = gcrTrack.getSyncMap();
    rawGcrSectorCache[currentTrack] = gcrSectorAtPos;

    rawGcrTrackValid[currentTrack] = true;

    if (trackModifiedByWrite)
    {
        rawGcrTrackDirty[currentTrack] = true;
        trackModifiedByWrite = false;
    }
}

void D2031::invalidateRawGcrCache()
{
    for (auto& t : rawGcrTrackCache)
        t.clear();

    for (auto& s : rawGcrSyncCache)
        s.clear();

    for (auto& p : rawGcrSectorCache)
        p.clear();

    rawGcrTrackValid.fill(false);
    rawGcrTrackDirty.fill(false);

    gcrTrack.clear();
    gcrTrack.getSyncMap().clear();
    gcrSectorAtPos.clear();
    gcrWrittenMask.clear();

    gcrPos = 0;
    gcrDirty = true;
}

void D2031::resetForMediaChange()
{
    // --- Media/GCR reset ---
    gcrPos = 0;
    gcrBitCounter = 0;
    gcrDirty = true;
    lastHeaderTrack = 0;
    lastHeaderSector = 0;
    haveLastHeader = false;
    diskWriteGate = false;
    pendingWritePos = 0;
    pendingWritePosValid = false;
    trackModifiedByWrite = false;
    lastHeaderPos = 0;
    lastHeaderValid = false;
    readSyncRun = 0;
    readAfterSync = false;
    lastRomHeaderTrack = 0;
    lastRomHeaderSector = 0;
    lastRomHeaderValid = false;
    lastRomHeaderPos = 0;
    lastRomHeaderCycle = 0;
    writeSyncRun = 0;
    writeAfterSync = false;
    writeGapRun = 0;
    readGcrHeaderProbe.clear();
    gcrTrack.clear();
    gcrTrack.getSyncMap().clear();
    gcrSectorAtPos.clear();
    gcrWrittenMask.clear();
    writeGcrBuffer.clear();
    invalidateRawGcrCache();

    updateIRQ();
}

void D2031::gcrAdvance(uint32_t dc)
{
    gcrBitCounter += static_cast<int>(dc);

    while (true)
    {
        uint8_t activeDensity = densityCode;

        const auto& speedZones = gcrTrack.getSpeedZones();

        if (!speedZones.empty())
        {
            const size_t speedPos = gcrPos % speedZones.size();
            activeDensity = speedZones[speedPos] & 0x03;
        }

        const int cyclesPerByte = cyclesPerByteFromDensity(activeDensity);

        if (gcrBitCounter < cyclesPerByte)
            break;

        gcrBitCounter -= cyclesPerByte;

        gcrTick();
    }
}

int D2031::cyclesPerByteFromDensity(uint8_t code) const
{
    static constexpr int kCycles[4] = { 32, 30, 28, 26 };

    return kCycles[code & 0x03];
}

void D2031::sampleHeaderAtCurrentPosition(size_t pos)
{
    if (gcrTrack.empty())
        return;

    constexpr size_t HEADER_GCR_SIZE = 10;

    const size_t n = gcrTrack.size();

    if (pos >= n)
        return;

    const size_t prev = (pos + n - 1) % n;

    if (prev >= gcrTrack.getSyncMap().size() ||
        gcrTrack.getSyncMap()[prev] == 0)
        return;

    uint8_t gcrHeader[HEADER_GCR_SIZE];

    for (size_t i = 0; i < HEADER_GCR_SIZE; ++i)
        gcrHeader[i] = gcrTrack.getTrackData()[(pos + i) % n];

    std::vector<uint8_t> raw;
    raw.reserve(8);

    if (!gcrCodec.decodeBytes(gcrHeader, HEADER_GCR_SIZE, raw))
        return;

    if (raw.size() != 8 || raw[0] != 0x08)
        return;

    const uint8_t sector = raw[2];
    const uint8_t track  = raw[3];
    const uint8_t id2    = raw[4];
    const uint8_t id1    = raw[5];

    const uint8_t expectedChecksum =  static_cast<uint8_t>(sector ^ track ^ id2 ^ id1);

    if (raw[1] != expectedChecksum)
        return;

    if (track < 1 || track > 35)
        return;

    if (sector >= gcrCodec.sectorsPerTrack1541(track))
        return;

    lastHeaderTrack = track;
    lastHeaderSector = sector;
    lastHeaderPos = pos;
    lastHeaderValid = true;
    haveLastHeader = true;

    // Native G64/NIB tracks determine their logical sector
    // from the decoded on-disk sector headers.
    if (diskImage && diskImage->supportsRawTracks())
        currentSector = sector;
}

void D2031::rebuildGCRTrackStream()
{
    gcrTrack.clear();
    gcrTrack.getSyncMap().clear();
    gcrSectorAtPos.clear();

    if (!diskLoaded || !diskImage)
        return;

    CBMImage* cbmImage = getCBMImage();

    // Build GCR data only for sector-addressable media.
    // G64/NIB images use the raw-track path.
    if (!cbmImage)
        return;

    // Preserve the D1541's zero-based internal track convention.
    const int track1based = static_cast<int>(currentTrack) + 1;

    if (track1based < 1 || track1based > 35)
        return;

    const int spt = gcrCodec.sectorsPerTrack1541(track1based);

    // Read the BAM to obtain the disk ID.
    auto bam = cbmImage->readSector(18, 0);

    if (bam.size() < 256)
        bam.resize(256, 0x00);

    const uint8_t id1 = bam[0xA2];
    const uint8_t id2 = bam[0xA3];

    // Append repeated bytes, sync markers, and sector tags.
    auto pushN = [&](uint8_t value, int count, bool isSync, uint8_t sectorTag)
    {
        auto& trackData = gcrTrack.getTrackData();

        trackData.insert(trackData.end(), count, value);

        gcrTrack.getSyncMap().insert(gcrTrack.getSyncMap().end(), count, isSync ? 1 : 0);
        gcrSectorAtPos.insert(gcrSectorAtPos.end(), count, sectorTag);
    };

    // Encode groups of four bytes into five GCR bytes.
    auto pushEncoded = [&](const uint8_t* input, size_t length, uint8_t sectorTag)
    {
        for (size_t i = 0; i < length; i += 4)
        {
            uint8_t encoded[5];

            gcrCodec.encode4Bytes(&input[i], encoded);

            auto& trackData = gcrTrack.getTrackData();

            trackData.insert(trackData.end(), encoded, encoded + 5);

            gcrTrack.getSyncMap().insert(gcrTrack.getSyncMap().end(), 5, 0);
            gcrSectorAtPos.insert(gcrSectorAtPos.end(), 5, sectorTag);
        }
    };

    constexpr int SYNC_LEN   = 10;
    constexpr int HEADER_GAP = 9;
    constexpr int TAIL_GAP   = 9;

    // Lead-in gap (not a sync region).
    pushN(0x55, 64, false, 0);

    for (int sector = 0; sector < spt; ++sector)
    {
        std::vector<uint8_t> sec = cbmImage->readSector(static_cast<uint8_t>(track1based), static_cast<uint8_t>(sector));

        if (sec.size() != 256)
            sec.assign(256, 0x00);

        // -------------------------------------------------
        // Sector header
        // -------------------------------------------------
        pushN(0xFF, SYNC_LEN, true, static_cast<uint8_t>(sector));

        uint8_t hdr[8] = {};

        hdr[0] = 0x08;
        hdr[2] = static_cast<uint8_t>(sector);
        hdr[3] = static_cast<uint8_t>(track1based);
        hdr[4] = id2;
        hdr[5] = id1;
        hdr[6] = 0x0F;
        hdr[7] = 0x0F;

        hdr[1] = static_cast<uint8_t>(hdr[2] ^ hdr[3] ^ hdr[4] ^ hdr[5]);

        pushEncoded(hdr, 8, static_cast<uint8_t>(sector));
        pushN(0x55, HEADER_GAP, false, static_cast<uint8_t>(sector));

        // -------------------------------------------------
        // Sector data
        // -------------------------------------------------
        pushN(0xFF, SYNC_LEN, true, static_cast<uint8_t>(sector));

        std::vector<uint8_t> raw(260, 0x00);

        raw[0] = 0x07;

        uint8_t checksum = 0;

        for (int i = 0; i < 256; ++i)
        {
            raw[1 + i] = sec[i];
            checksum ^= sec[i];
        }

        raw[257] = checksum;
        raw[258] = 0x00;
        raw[259] = 0x00;

        pushEncoded(raw.data(), raw.size(), static_cast<uint8_t>(sector));
        pushN(0x55, TAIL_GAP, false, static_cast<uint8_t>(sector));
    }

    // Trailing gap.
    pushN(0x55, 128, false, 0);

    // Ensure synchronization metadata matches track length.
    if (gcrTrack.getSyncMap().size() != gcrTrack.size())
    {
        gcrTrack.getSyncMap().assign(
            gcrTrack.size(), 0);
    }

    gcrPos = 0;

    gcrWrittenMask.assign(gcrTrack.size(), 0);
    d2031mem.getVIA2().clearMechBytePending();
}

void D2031::flushAllDirtyRawTracksToImage()
{
    if (!diskLoaded || !diskImage)
        return;

    if (!diskImage->supportsSectorAccess() || diskImage->supportsRawTracks())
        return;

    // Capture pending changes on the active track.
    saveCurrentRawTrackToCache();

    // Preserve the complete mechanical and GCR state.
    const uint8_t savedTrack = currentTrack;
    const size_t savedPos = gcrPos;
    const bool savedGcrDirty = gcrDirty;

    const GCRTrackStream savedGcrTrack = gcrTrack;
    const std::vector<uint8_t> savedSectorMap =
        gcrSectorAtPos;

    // Decode all dirty cached tracks.
    for (size_t t = 0; t < rawGcrTrackDirty.size(); ++t)
    {
        if (!rawGcrTrackDirty[t])
            continue;

        if (!rawGcrTrackValid[t])
            continue;

        currentTrack = static_cast<uint8_t>(t);

        gcrTrack.getTrackData() = rawGcrTrackCache[t];
        gcrTrack.getSyncMap() = rawGcrSyncCache[t];
        gcrSectorAtPos = rawGcrSectorCache[t];

        // Position is irrelevant while decoding sectors.
        gcrPos = 0;

        flushCurrentRawTrackToImage();
    }

    // Restore the active drive state.
    currentTrack = savedTrack;
    gcrTrack = savedGcrTrack;
    gcrSectorAtPos = savedSectorMap;
    gcrPos = savedPos;
    gcrDirty = savedGcrDirty;
}

void D2031::flushCurrentRawTrackToImage()
{
    if (!diskLoaded || !diskImage)
        return;

    if (!diskImage->supportsSectorAccess() || diskImage->supportsRawTracks())
        return;

    CBMImage* cbmImage = getCBMImage();

    if (!cbmImage)
        return;

    if (currentTrack >= rawGcrTrackDirty.size())
        return;

    if (!rawGcrTrackDirty[currentTrack])
        return;

    // Internal track numbers are zero-based.
    // D64 sector addressing is one-based.
    const uint8_t track1based = static_cast<uint8_t>(currentTrack + 1);

    const int spt = gcrCodec.sectorsPerTrack1541(track1based);

    int written = 0;
    int failed = 0;

    for (int sector = 0; sector < spt; ++sector)
    {
        std::vector<uint8_t> sectorBytes;

        // Decode the sector from the current GCR track.
        if (!decodeRawSectorFromCurrentTrack(track1based, static_cast<uint8_t>(sector), sectorBytes))
        {
            ++failed;
            continue;
        }

        // Each Commodore sector must contain 256 bytes.
        if (sectorBytes.size() != 256)
        {
            ++failed;
            continue;
        }

        // Write decoded sector data to the image.
        if (cbmImage->writeSector(track1based, static_cast<uint8_t>(sector), sectorBytes))
            ++written;
        else
            ++failed;
    }

    // Only mark the track clean if every sector
    // was successfully decoded and written.
    if (failed == 0 && written == spt)
        rawGcrTrackDirty[currentTrack] = false;
}

bool D2031::decodeRawSectorFromCurrentTrack(uint8_t track, uint8_t sector, std::vector<uint8_t>& outSector)
{
    outSector.clear();

    if (gcrTrack.empty())
        return false;

    const size_t headerPos = findHeaderPosForSector(track, sector);

    if (headerPos == SIZE_MAX)
        return false;

    const size_t n = gcrTrack.size();

    constexpr size_t DATA_GCR_SIZE = 325;

    // After the sector header, search for the corresponding
    // GCR data block.
    //
    // Do not assume a fixed offset because modified tracks
    // may contain different gap lengths.
    const size_t scanStart = (headerPos + 10) % n;

    for (size_t offset = 0; offset < 128; ++offset)
    {
        const size_t dataStart = (scanStart + offset) % n;

        std::vector<uint8_t> gcrBlock;
        gcrBlock.reserve(DATA_GCR_SIZE);

        // Extract the complete encoded data block.
        // Handle wrapping around the circular track.
        for (size_t i = 0; i < DATA_GCR_SIZE; ++i)
            gcrBlock.push_back(gcrTrack.getTrackData()[(dataStart + i) % n]);

        std::vector<uint8_t> raw;
        raw.reserve(260);

        // Decode 325 GCR bytes into 260 raw bytes.
        if (!gcrCodec.decodeBytes(gcrBlock.data(), DATA_GCR_SIZE, raw))
            continue;

        if (raw.size() != 260)
            continue;

        // Commodore sector data block marker.
        if (raw[0] != 0x07)
            continue;

        // Validate sector data checksum.
        uint8_t checksum = 0;

        for (int i = 0; i < 256; ++i)
            checksum ^= raw[1 + i];

        if (checksum != raw[257])
            continue;

        // Extract the 256-byte sector payload.
        outSector.assign(raw.begin() + 1, raw.begin() + 257);

        return true;
    }

    return false;
}

size_t D2031::findHeaderPosForSector(uint8_t track, uint8_t sector) const
{
    if (gcrTrack.empty())
        return SIZE_MAX;

    constexpr size_t HEADER_GCR_SIZE = 10;

    const size_t n = gcrTrack.size();

    for (size_t pos = 0; pos < n; ++pos)
    {
        const size_t prev = (pos + n - 1) % n;

        // Only examine positions immediately following
        // a GCR synchronization region.
        if (prev >= gcrTrack.getSyncMap().size() || gcrTrack.getSyncMap()[prev] == 0)
            continue;

        uint8_t gcrHeader[HEADER_GCR_SIZE];

        // Read the encoded sector header, allowing the
        // header to wrap around the circular track.
        for (size_t i = 0; i < HEADER_GCR_SIZE; ++i)
            gcrHeader[i] = gcrTrack.getTrackData()[(pos + i) % n];

        std::vector<uint8_t> raw;
        raw.reserve(8);

        // Decode 10 GCR bytes into 8 raw bytes.
        if (!gcrCodec.decodeBytes(gcrHeader, HEADER_GCR_SIZE, raw))
            continue;

        if (raw.size() != 8 || raw[0] != 0x08)
            continue;

        const uint8_t decodedSector = raw[2];
        const uint8_t decodedTrack  = raw[3];
        const uint8_t id2           = raw[4];
        const uint8_t id1           = raw[5];

        // Validate the Commodore sector-header checksum.
        const uint8_t expectedChecksum = static_cast<uint8_t>(decodedSector ^ decodedTrack ^ id2 ^ id1);

        if (raw[1] != expectedChecksum)
            continue;

        // Return the GCR position of the matching header.
        if (decodedTrack == track && decodedSector == sector)
            return pos;
    }

    return SIZE_MAX;
}

CBMImage* D2031::getCBMImage()
{
    return dynamic_cast<CBMImage*>(diskImage.get());
}

const CBMImage* D2031::getCBMImage() const
{
    return dynamic_cast<const CBMImage*>(diskImage.get());
}

uint32_t D2031::executeCPUCycle()
{
    // Execute the drive CPU.
    driveCPU.tick();

    uint32_t dc = driveCPU.getElapsedCycles();

    if (dc == 0)
        dc = 1;

    // Advance both VIA chips and update IRQ.
    d2031mem.tick(dc);

    // Advance disk rotation and GCR processing.
    if (motorOn && diskLoaded)
        gcrAdvance(dc);

    // Update activity indicators.
    const bool ledOn = d2031mem.getVIA2().isLedOn();

    if (ledOn && motorOn && diskLoaded)
    {
        uiTrack = currentTrack;
        uiSector = currentSector;
    }

    uiLedWasOn = ledOn;

    return dc;
}

std::vector<DriveHardwareInfo> D2031::enumerateDriveHardware() const
{
    return
    {
        {
            0,
            DriveHardwareType::CPU,
            "MAIN-6502",
            -1,
            false,
            0,
            0
        },
        {
            1,
            DriveHardwareType::Bus,
            "CPU-BUS",
            0,
            false,
            0,
            0
        },
        {
            2,
            DriveHardwareType::Memory,
            "DRIVE-MEMORY",
            0,
            false,
            0,
            0
        },
        {
            3,
            DriveHardwareType::VIA6522,
            "VIA1-IEEE488",
            0,
            true,
            0x1800,
            0x10
        },
        {
            4,
            DriveHardwareType::VIA6522,
            "VIA2-DISK",
            0,
            true,
            0x1C00,
            0x10
        },
        {
            5,
            DriveHardwareType::Mechanism,
            "FLOPPY-0",
            -1,
            false,
            0,
            0
        }
    };
}

bool D2031::getHardwareMechanismDebug(uint32_t hardwareId, DriveMechanismDebugView& view) const
{
    // The 2031 has one floppy mechanism.
    if (hardwareId != 5)
        return false;

    view = DriveMechanismDebugView{};

    view.mechanismId = 0;
    view.name = "FLOPPY-0";

    // -----------------------------------------
    // Disk information
    // -----------------------------------------

    view.diskInserted = diskLoaded;

    view.diskPath = diskLoaded ? loadedDiskName : std::string{};

    view.hasWriteProtect = true;
    view.writeProtected = diskWriteProtected;

    // -----------------------------------------
    // Motor / Head
    // -----------------------------------------

    view.motorOn = motorOn;

    view.track = currentTrack;
    view.sector = currentSector;

    view.hasHalfTrack = true;
    view.halfTrack = static_cast<uint8_t>(halfTrackPos);

    // Single-sided drive.
    view.hasSide = false;

    // -----------------------------------------
    // GCR
    // -----------------------------------------

    view.hasGCR = true;

    view.gcrValid = diskLoaded && !gcrDirty && !gcrTrack.empty();

    view.gcrPosition = gcrPos;

    view.loadedGCRTrack = view.gcrValid ? static_cast<uint8_t>(currentTrack + 1) : 0;

    // -----------------------------------------
    // Additional debug capabilities
    // -----------------------------------------

    view.hasStepperPhase = false;
    view.hasDiskSignals = false;
    view.hasDataLatches = false;
    view.hasDirtyState = false;

    return true;
}

CPU* D2031::getHardwareCPU(uint32_t id)
{
    if (id == 0)
        return &driveCPU;

    return nullptr;
}

CPUBus* D2031::getHardwareBus(uint32_t id)
{
    if (id == 1)
        return &d2031Bus;

    return nullptr;
}

DriveVIABase* D2031::getHardwareVIA(uint32_t id)
{
    switch (id)
    {
        case 3:
            return &d2031mem.getVIA1();

        case 4:
            return &d2031mem.getVIA2();

        default:
            return nullptr;
    }
}

bool D2031::getDriveCPUContext(uint32_t cpuId, DriveCPUContext& context)
{
    context = {};

    if (cpuId != 0)
        return false;

    context.cpuId = 0;
    context.busId = 1;

    context.cpu = getHardwareCPU(0);
    context.bus = getHardwareBus(1);

    return context.cpu != nullptr && context.bus != nullptr;
}

bool D2031::debugStepCPU(uint32_t cpuId)
{
    if (cpuId != 0)
        return false;

    executeCPUCycle();

    return true;
}

DriveStepResult D2031::debugStepInstruction(uint32_t cpuId)
{
    if (cpuId != 0)
        return DriveStepResult::InvalidCPU;

    constexpr uint32_t MAX_STEP_CYCLES = 10000;

    uint32_t cyclesExecuted = 0;

    // Complete any instruction already in progress.
    while (!driveCPU.isAtInstructionBoundary())
    {
        if (cyclesExecuted >= MAX_STEP_CYCLES)
            return DriveStepResult::Stalled;

        executeCPUCycle();
        ++cyclesExecuted;
    }

    // Start the next instruction.
    if (cyclesExecuted >= MAX_STEP_CYCLES)
        return DriveStepResult::Stalled;

    executeCPUCycle();
    ++cyclesExecuted;

    // Finish the instruction's remaining cycles.
    while (!driveCPU.isAtInstructionBoundary())
    {
        if (cyclesExecuted >= MAX_STEP_CYCLES)
            return DriveStepResult::Stalled;

        executeCPUCycle();
        ++cyclesExecuted;
    }

    return DriveStepResult::Completed;
}
