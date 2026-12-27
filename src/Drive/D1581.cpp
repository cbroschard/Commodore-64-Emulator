// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Drive/D1581.h"
#include "IEC/IECBus.h"

D1581::D1581(int deviceNumber, const std::string& romName) :
    motorOn(false),
    currentSide(0),
    atnLineLow(false),
    clkLineLow(false),
    dataLineLow(false),
    srqAsserted(false),
    iecLinesPrimed(false),
    diskLoaded(false),
    diskWriteProtected(false),
    lastError(DriveError::NONE),
    currentTrack(17),
    currentSector(0),
    uiTrack(17),
    uiSector(0),
    uiLedWasOn(false),
    powerLedOn(false),
    activityLedOn(false),
    activityPulseFrames(0),
    lastHostClkLow(false),
    pendingClkReleaseCycles(0)
{
    setDeviceNumber(deviceNumber);

    d1581mem.attachPeripheralInstance(this);
    d1581mem.attachCPUInstance(&driveCPU);

    d1581Bus.attachMemoryInstance(&d1581mem);
    driveCPU.attachCPUBusInstance(&d1581Bus);

    // Enable cycle-based CPU execution for accurate drive timing.
    driveCPU.setUseMicroOps(true);

    driveCPU.attachExecutionHistoryInstance(&executionHistory);

    // Disabled by default to minimize overhead.
    executionHistory.setEnabled(false);

    driveCPU.attachIRQLineInstance(&irq);

    if (!d1581mem.initialize(romName))
    {
        throw std::runtime_error("Unable to start drive, ROM not loaded!\n");
    }

    reset();
}

D1581::~D1581()
{
    flushAndSaveDisk();
}

void D1581::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("D158");

    // Version
    wrtr.writeU32(4);

    // Identity / basic config
    wrtr.writeU8(static_cast<uint8_t>(deviceNumber));

    // Disk attachment info
    wrtr.writeBool(diskLoaded);
    wrtr.writeBool(diskWriteProtected);
    wrtr.writeString(loadedDiskName);

    // Drive configuration / status
    wrtr.writeU8(currentSide);
    wrtr.writeU8(static_cast<uint8_t>(lastError));
    wrtr.writeU8(static_cast<uint8_t>(currentDriveStatus));

    // CPU state
    driveCPU.saveStatePayload(wrtr);
    driveCPU.saveStateExtendedPayload(wrtr);

    // Version 4: Preserve in-progress CPU execution.
    driveCPU.saveMicroOpState(wrtr);

    // Mechanics / runtime state
    wrtr.writeBool(motorOn);
    wrtr.writeU8(currentTrack);
    wrtr.writeU8(currentSector);

    // IEC protocol + line levels
    wrtr.writeBool(atnLineLow);
    wrtr.writeBool(clkLineLow);
    wrtr.writeBool(dataLineLow);
    wrtr.writeBool(srqAsserted);

    wrtr.writeBool(iecLinesPrimed);

    // Memory + chips in memory map
    d1581mem.saveState(wrtr);

    d1581mem.getCIA().saveState(wrtr);
    d1581mem.getFDC().saveState(wrtr);

    wrtr.writeBool(lastHostClkLow);
    wrtr.writeU8(pendingClkReleaseCycles);

    wrtr.endChunk();
}

bool D1581::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "D158", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    // Version
    uint32_t ver = 0;
    if (!rdr.readU32(ver))                                  { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 2 && ver != 3 && ver != 4)                   { rdr.exitChunkPayload(chunk); return false; }

    // Identity / basic config
    uint8_t devU8 = 0;
    if (!rdr.readU8(devU8))                                 { rdr.exitChunkPayload(chunk); return false; }
    setDeviceNumber(static_cast<int>(devU8));

    // Disk attachment info
    bool savedDiskLoaded = false;
    bool savedWriteProtected = false;
    std::string savedDiskName;

    if (!rdr.readBool(savedDiskLoaded))                     { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(savedWriteProtected))                 { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readString(savedDiskName))                     { rdr.exitChunkPayload(chunk); return false; }

    // Drive configuration / status
    uint8_t savedSide = 0;
    uint8_t savedLastError = 0;
    uint8_t savedDriveStatus = 0;

    if (!rdr.readU8(savedSide))                             { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(savedLastError))                        { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(savedDriveStatus))                      { rdr.exitChunkPayload(chunk); return false; }

    if (savedDiskLoaded)
    {
        if (savedDiskName.empty())
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        // Mount the image referenced by the saved state.
        loadDisk(savedDiskName);

        // Verify that the requested image was actually mounted.
        if (!diskLoaded || !diskImage || loadedDiskName != savedDiskName)
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }
    }
    else
    {
        // The saved state contains no disk.
        // Refuse to remove the current disk if saving fails.
        if (!tryFlushAndSaveDisk())
        {
            std::cerr
                << "[D1581] Cannot restore diskless state: "
                   "unsaved disk changes remain.\n";

            rdr.exitChunkPayload(chunk);
            return false;
        }

        resetForMediaChange();

        diskImage.reset();
        loadedDiskName.clear();
        diskLoaded = false;
        diskWriteProtected = false;
    }

    // Restore authoritative media and drive-status values
    diskLoaded = savedDiskLoaded;
    diskWriteProtected = savedWriteProtected;
    loadedDiskName = savedDiskLoaded ? savedDiskName : std::string{};

    currentSide = savedSide;
    lastError = static_cast<DriveError>(savedLastError);
    currentDriveStatus = static_cast<DriveStatus>(savedDriveStatus);

    // CPU state
    if (!driveCPU.loadStatePayload(rdr))                    { rdr.exitChunkPayload(chunk); return false; }
    if (!driveCPU.loadStateExtendedPayload(chunk, rdr))     { rdr.exitChunkPayload(chunk); return false; }

    // Version 4: Restore in-progress CPU execution.
    if (ver >= 4)
    {
        if (!driveCPU.loadMicroOpState(rdr))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }
    }

    // Mechanics / runtime state
    if (!rdr.readBool(motorOn))                             { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(currentTrack))                          { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readU8(currentSector))                         { rdr.exitChunkPayload(chunk); return false; }

    // IEC protocol + line levels
    if (!rdr.readBool(atnLineLow))                          { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(clkLineLow))                          { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(dataLineLow))                         { rdr.exitChunkPayload(chunk); return false; }
    if (!rdr.readBool(srqAsserted))                         { rdr.exitChunkPayload(chunk); return false; }

    if (!rdr.readBool(iecLinesPrimed))                      { rdr.exitChunkPayload(chunk); return false; }

    // Memory + chips
    if (!d1581mem.loadState(rdr))                           { rdr.exitChunkPayload(chunk); return false; }
    if (!d1581mem.getCIA().loadState(rdr))                  { rdr.exitChunkPayload(chunk); return false; }
    if (!d1581mem.getFDC().loadState(rdr))                  { rdr.exitChunkPayload(chunk); return false; }

    // Default timing state for older snapshots.
    bool savedHostClkLow = false;
    uint8_t savedClkReleaseCycles = 0;

    // Version 3: IEC CLK release synchronization.
    if (ver >= 3)
    {
        if (!rdr.readBool(savedHostClkLow) || !rdr.readU8(savedClkReleaseCycles))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        // Reject invalid synchronization state.
        if (savedClkReleaseCycles > IEC_CLK_RELEASE_DELAY || (savedHostClkLow && savedClkReleaseCycles > 0))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }
    }

    rdr.exitChunkPayload(chunk);

    // Post-restore fixups

    // Ensure the FDC remains configured for 1581 physical sectors
    d1581mem.getFDC().setSectorSize(512);

    // Synchronize CIA inputs with the restored global IEC bus state.
    forceSyncIEC();

    // Restore the drive's SRQ output.
    peripheralAssertSrq(srqAsserted);

    // Restore pending IEC synchronization state after the
    // initial bus synchronization has completed.
    if (ver >= 3)
    {
        lastHostClkLow = savedHostClkLow;
        pendingClkReleaseCycles = savedClkReleaseCycles;

        syncLiveIECInputs();
    }

    // IRQ is derived from the restored CIA and FDC states.
    updateIRQ();

    // Finalize CPU restoration while preserving
    // the restored micro-operation execution context.
    driveCPU.postLoadState();

    // UI state is derived rather than serialized
    uiTrack = currentTrack;
    uiSector = currentSector;
    uiLedWasOn = false;
    powerLedOn = true;
    activityLedOn = false;
    activityPulseFrames = 0;

    return true;
}

void D1581::reset()
{
    motorOn = false;

    // Status
    lastError           = DriveError::NONE;
    currentDriveStatus  = DriveStatus::IDLE;
    currentTrack        = 17;
    currentSector       = 0;

    // IEC BUS line state
    atnLineLow          = false;
    clkLineLow          = false;
    dataLineLow         = false;
    srqAsserted         = false;

    // IEC communication
    iecLinesPrimed      = false;

    // Drive/Peripheral protocol state
    listening = false;
    talking   = false;

    currentSecondaryAddress = 0xFF;

    shiftReg      = 0;
    bitsProcessed = 0;

    currentDriveBusState = IECDriveBusState::IDLE;

    // UI activity
    uiTrack       = currentTrack;
    uiSector      = currentSector;
    uiLedWasOn    = false;
    powerLedOn    = true;
    activityLedOn = false;

    lastHostClkLow          = false;
    pendingClkReleaseCycles = 0;

    // Release actual IEC outputs
    peripheralAssertClk(false);
    peripheralAssertData(false);
    peripheralAssertSrq(false);

    if (iecBus)
    {
        iecBus->unTalk(deviceNumber);
        iecBus->unListen(deviceNumber);
    }

    // Set correct sector size for D81.
    d1581mem.getFDC().setSectorSize(512);

    d1581mem.reset();
    driveCPU.reset();

    executionHistory.clear();

    forceSyncIEC();
    updateIRQ();
}

void D1581::tick(uint32_t cycles)
{
    while (cycles-- > 0)
    {
        if (checkBreakpoint())
            return;

        executeCPUCycle();
    }
}

void D1581::syncTrackFromFDC()
{
    auto* fdc = &d1581mem.getFDC();
    if (!fdc) return;

    currentTrack = fdc->getCurrentTrack();
}

void D1581::unloadDisk()
{
    // Save pending disk changes before ejecting.
    // If saving fails, preserve the mounted disk.
    if (!tryFlushAndSaveDisk())
    {
        std::cerr
            << "[D1581] Cannot eject disk: "
               "unsaved changes remain.\n";

        return;
    }

    diskImage.reset();
    diskLoaded = false;
    diskWriteProtected = false;
    loadedDiskName.clear();

    lastError          = DriveError::NO_DISK;
    currentDriveStatus = DriveStatus::IDLE;
}

void D1581::forceSyncIEC()
{
    pendingClkReleaseCycles = 0;

    if (!iecBus)
    {
        lastHostClkLow = false;
        return;
    }

    lastHostClkLow = iecBus->getC64DrivesClkLow();

    atnLineLow  = !iecBus->readAtnLine();
    clkLineLow  = !iecBus->readClkLine();
    dataLineLow = !iecBus->readDataLine();

    const bool srqInLow = !iecBus->readSrqLine();

    d1581mem.getCIA().primeAtnLevel(atnLineLow);
    d1581mem.getCIA().setIECInputs(atnLineLow, clkLineLow, dataLineLow, srqInLow);
}

void D1581::atnChanged(bool atnLow)
{
    (void)atnLow;
    syncLiveIECInputs();
}

void D1581::clkChanged(bool clkLow)
{
    (void)clkLow;
    syncLiveIECInputs();
}

void D1581::dataChanged(bool dataLow)
{
    (void)dataLow;
    syncLiveIECInputs();
}

void D1581::onListen()
{
    listening = true;
    talking   = false;

    // After LISTEN, next byte is also a secondary address.
    currentSecondaryAddress = 0xFF;

    // Clear stale transfer/handshake state inherited from Peripheral/Drive.
    shiftReg      = 0;
    bitsProcessed = 0;
}

void D1581::onUnListen()
{
    listening = false;

    shiftReg      = 0;
    bitsProcessed = 0;

    peripheralAssertData(false);
    peripheralAssertClk(false);
    peripheralAssertSrq(false);

    currentDriveBusState = IECDriveBusState::IDLE;
    currentDriveStatus   = DriveStatus::IDLE;
    activityLedOn        = false;
}

void D1581::onTalk()
{
    talking   = true;
    listening = false;

    // After TALK, the next byte from the C64 is a secondary address.
    currentSecondaryAddress = 0xFF;

    // Clear stale receive state.
    shiftReg      = 0;
    bitsProcessed = 0;

    peripheralAssertClk(false);
}

void D1581::onUnTalk()
{
    talking = false;

    shiftReg      = 0;
    bitsProcessed = 0;

    peripheralAssertData(false);
    peripheralAssertClk(false);
    peripheralAssertSrq(false);

    currentDriveBusState = IECDriveBusState::IDLE;
    currentDriveStatus   = DriveStatus::IDLE;
    activityLedOn        = false;
}

void D1581::onSecondaryAddress(uint8_t sa)
{
    currentSecondaryAddress = sa;
}

void D1581::updateIRQ()
{
    const bool ciaIRQ = d1581mem.getCIA().checkIRQActive();

    if (ciaIRQ)
        irq.raiseIRQ(IRQLine::D1581_IRQ);
    else
        irq.clearIRQ(IRQLine::D1581_IRQ);
}

bool D1581::fdcReadSector(uint8_t track, uint8_t sector, uint8_t* buffer, size_t length)
{
    if (!diskLoaded || !diskImage || !buffer || length == 0)
    {
        lastError = DriveError::NO_DISK;
        currentDriveStatus = DriveStatus::ERROR;
        return false;
    }

    currentDriveStatus = DriveStatus::READING;

    const uint16_t d81Track = mapFdcTrackToD81Track(track);

    uint8_t logicalSector0 = 0;
    uint8_t logicalSector1 = 0;

    if (!mapFdcSectorToD81Sectors(getCurrentSide() & 1,
                                  sector,
                                  logicalSector0,
                                  logicalSector1))
    {
        lastError = DriveError::BAD_SECTOR;
        currentDriveStatus = DriveStatus::ERROR;
        return false;
    }

    auto part0 = diskImage->readSector(static_cast<uint8_t>(d81Track), logicalSector0);
    auto part1 = diskImage->readSector(static_cast<uint8_t>(d81Track), logicalSector1);

    if (part0.empty() || part1.empty())
    {

        lastError = DriveError::BAD_SECTOR;
        currentDriveStatus = DriveStatus::ERROR;
        return false;
    }

    std::memset(buffer, 0x00, length);

    const size_t copy0 = std::min<size_t>(part0.size(), std::min<size_t>(256, length));
    std::memcpy(buffer, part0.data(), copy0);

    size_t copy1 = 0;

    if (length > 256)
    {
        copy1 = std::min<size_t>(part1.size(), std::min<size_t>(256, length - 256));
        std::memcpy(buffer + 256, part1.data(), copy1);
    }

    pulseDiskActivity(track, sector);

    lastError           = DriveError::NONE;
    currentDriveStatus  = DriveStatus::IDLE;

    return true;
}

bool D1581::fdcWriteSector(uint8_t track, uint8_t sector, const uint8_t* buffer, size_t length)
{
    if (!diskLoaded || !diskImage || !buffer || length == 0)
    {
        lastError = DriveError::NO_DISK;
        return false;
    }

    if (fdcIsWriteProtected())
    {
        return false;
    }

    const uint16_t d81Track = mapFdcTrackToD81Track(track);

    uint8_t logicalSector0 = 0;
    uint8_t logicalSector1 = 0;

    if (!mapFdcSectorToD81Sectors(getCurrentSide() & 1, sector, logicalSector0, logicalSector1))
    {
        lastError = DriveError::BAD_SECTOR;
        return false;
    }

    std::vector<uint8_t> part0(256, 0x00);
    std::vector<uint8_t> part1(256, 0x00);

    const size_t copy0 = std::min<size_t>(256, length);
    std::memcpy(part0.data(), buffer, copy0);

    size_t copy1 = 0;

    if (length > 256)
    {
        copy1 = std::min<size_t>(256, length - 256);
        std::memcpy(part1.data(), buffer + 256, copy1);
    }

    const bool ok0 = diskImage->writeSector(static_cast<uint8_t>(d81Track), logicalSector0, part0);
    const bool ok1 = diskImage->writeSector(static_cast<uint8_t>(d81Track), logicalSector1, part1);

    if (ok0 && ok1)
    {
        pulseDiskActivity(track, sector);

        lastError           = DriveError::NONE;
        currentDriveStatus  = DriveStatus::IDLE;
        return true;
    }

    lastError = DriveError::BAD_SECTOR;
    return false;
}

void D1581::loadDisk(const std::string& path)
{
    // Prepare the replacement image first.
    auto img = DiskFactory::create(path);

    if (!img)
    {
        std::cerr
            << "[D1581] Failed to create disk image: "
            << path << '\n';

        lastError = DriveError::NO_DISK;
        return;
    }

    // The 1581 expects a CBM sector-backed image.
    CBMImage* cbmImage = dynamic_cast<CBMImage*>(img.get());

    if (!cbmImage)
    {
        std::cerr
            << "[D1581] Unsupported disk image: "
            << path << '\n';

        lastError = DriveError::NO_DISK;
        return;
    }

    // Load the new image without disturbing the old one.
    if (!cbmImage->loadDisk(path))
    {
        std::cerr
            << "[D1581] Failed to load disk image: "
            << path << '\n';

        lastError = DriveError::NO_DISK;
        return;
    }

    // Save pending changes to the existing disk.
    // Refuse replacement if saving fails.
    if (!tryFlushAndSaveDisk())
    {
        std::cerr
            << "[D1581] Cannot replace disk: "
               "unsaved changes remain.\n";

        return;
    }

    // The old disk is safe and the new image is ready.
    resetForMediaChange();

    // Transfer ownership from Disk to CBMImage.
    // The dynamic_cast above already verified the type.
    img.release();
    diskImage.reset(cbmImage);;

    diskWriteProtected = diskImage->isWriteProtected();

    diskLoaded          = true;
    loadedDiskName      = path;
    lastError           = DriveError::NONE;
    activityLedOn       = false;
    activityPulseFrames = 0;
    uiLedWasOn          = false;
    uiTrack             = currentTrack;
    uiSector            = currentSector;

    forceSyncIEC();
    updateIRQ();
}

uint16_t D1581::mapFdcTrackToD81Track(uint8_t fdcTrack) const
{
    // Physical FDC cylinder 0..79 maps to D81 logical track 1..80.
    return uint16_t(fdcTrack) + 1;
}

bool D1581::mapFdcSectorToD81Sectors(uint8_t side,
                                     uint8_t fdcSector,
                                     uint8_t& logicalSector0,
                                     uint8_t& logicalSector1) const
{
    // A 1581 uses 10 physical MFM sectors per track (1-10)
    if (fdcSector < 1 || fdcSector > 10)
        return false;

    uint8_t base = static_cast<uint8_t>((fdcSector - 1) * 2);

    // If reading Side 1, shift into the upper 20 logical sectors of the D81 track
    if (side != 0)
    {
        base += 20;
    }

    logicalSector0 = base;
    logicalSector1 = static_cast<uint8_t>(base + 1);
    return true;
}

void D1581::getDriveIndicators(std::vector<Indicator>& out) const
{
    out.clear();

    Indicator pwr;
    pwr.name = "PWR";
    pwr.on = isPowerLedOn();
    pwr.color = IDriveIndicatorView::DriveIndicatorColor::Red;
    out.push_back(std::move(pwr));

    Indicator act;
    act.name = "ACT";
    act.on = activityLedOn;
    act.color = IDriveIndicatorView::DriveIndicatorColor::Green;
    out.push_back(std::move(act));

    if (activityPulseFrames > 0)
        --activityPulseFrames;
}

bool D1581::tryFlushAndSaveDisk()
{
    // No disk means there is nothing to save.
    if (!diskImage)
        return true;

    // No changes means saving is unnecessary.
    if (!diskImage->isDirty())
        return true;

    // A modified disk must have a valid destination.
    if (loadedDiskName.empty())
    {
        std::cerr
            << "[D1581] Cannot save modified disk: "
            << "image path is empty.\n";

        return false;
    }

    // Attempt to save the modified image.
    if (!diskImage->saveDisk(loadedDiskName))
    {
        std::cerr
            << "[D1581] Failed to save disk image: "
            << loadedDiskName << '\n';

        return false;
    }

    // Only clear dirty state after successful persistence.
    diskImage->clearDirty();

    return true;
}

void D1581::flushAndSaveDisk()
{
    // Preserve the original void interface.
    // The failure-aware method performs the actual save.
    (void)tryFlushAndSaveDisk();
}

void D1581::pulseDiskActivity(uint8_t track, uint8_t sector)
{
    currentTrack  = track;
    currentSector = sector;

    uiTrack  = track;
    uiSector = sector;

    // UI poll frames, not emulated drive cycles.
    // 80 gives a visible activity lamp during 1581 loads.
    activityPulseFrames = 80;
}

void D1581::resetForMediaChange()
{
    // IEC line levels
    atnLineLow      = false;
    clkLineLow      = false;
    dataLineLow     = false;
    srqAsserted     = false;
    iecLinesPrimed  = false;

    // Drive/Peripheral protocol state
    listening = false;
    talking   = false;

    currentSecondaryAddress = 0xFF;

    shiftReg      = 0;
    bitsProcessed = 0;

    currentDriveBusState        = IECDriveBusState::IDLE;
    currentDriveStatus          = DriveStatus::IDLE;
    lastError                   = DriveError::NONE;

    // Runtime/UI
    activityLedOn               = false;
    activityPulseFrames         = 0;
    uiLedWasOn                  = false;
    uiTrack                     = currentTrack;
    uiSector                    = currentSector;

    // Release actual IEC outputs
    peripheralAssertClk(false);
    peripheralAssertData(false);
    peripheralAssertSrq(false);

    if (iecBus)
    {
        iecBus->unTalk(deviceNumber);
        iecBus->unListen(deviceNumber);
    }

    // Reset 1581-local chips/CPU for a clean media transition.
    d1581mem.getFDC().setSectorSize(512);
    d1581mem.reset();
    driveCPU.reset();

    forceSyncIEC();
    updateIRQ();
}

void D1581::syncLiveIECInputs()
{
    if (!iecBus)
        return;

    const bool hostClkLow = iecBus->getC64DrivesClkLow();

    // Detect the C64 releasing CLK.
    if (lastHostClkLow && !hostClkLow)
        pendingClkReleaseCycles = IEC_CLK_RELEASE_DELAY;

    // A new CLK assertion cancels a pending release.
    if (hostClkLow)
        pendingClkReleaseCycles = 0;

    lastHostClkLow = hostClkLow;

    atnLineLow = !iecBus->readAtnLine();

    // Temporarily retain the previous low CLK input
    // while the host release is pending.
    clkLineLow = !iecBus->readClkLine() || pendingClkReleaseCycles > 0;

    dataLineLow = !iecBus->readDataLine();

    const bool srqInLow = !iecBus->readSrqLine();

    d1581mem.getCIA().setIECInputs(atnLineLow, clkLineLow, dataLineLow, srqInLow);
}

void D1581::executeCPUCycle()
{
    // Refresh the input state, including host output
    // changes that did not change the resolved bus.
    syncLiveIECInputs();

    // Advance the drive CPU by one external CPU cycle.
    driveCPU.tick();

    // Advance the CIA and FDC by the same amount.
    d1581mem.tick(1);

    // Advance the experimental CLK release delay.
    if (pendingClkReleaseCycles > 0)
    {
        --pendingClkReleaseCycles;

        if (pendingClkReleaseCycles == 0)
            syncLiveIECInputs();
    }

    // Synchronize interrupt state.
    updateIRQ();

    // Update the activity indicators.
    const bool visibleActivity = activityLedOn || activityPulseFrames > 0;

    if (visibleActivity)
    {
        uiTrack = currentTrack;
        uiSector = currentSector;
    }

    uiLedWasOn = visibleActivity;
}

IECDriveSnapshot D1581::snapshotIEC() const
{
    IECDriveSnapshot s{};

    // Observed IEC bus levels
    s.atnLow  = getAtnLineLow();
    s.clkLow  = getClkLineLow();
    s.dataLow = getDataLineLow();
    s.srqLow  = getSRQAsserted();

    // Lines asserted by this drive
    s.drvAssertAtn  = assertAtn;
    s.drvAssertClk  = assertClk;
    s.drvAssertData = assertData;
    s.drvAssertSrq  = assertSrq;

    // IEC protocol state
    s.busState = currentDriveBusState;
    s.listening = listening;
    s.talking = talking;
    s.secondaryAddress = currentSecondaryAddress;

    // Legacy serial receive state
    s.shiftReg = shiftReg;
    s.bitsProcessed = bitsProcessed;

    return s;
}

std::vector<DriveHardwareInfo> D1581::enumerateDriveHardware() const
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
            DriveHardwareType::CIA8520,
            "CIA-IEC",
            0,
            true,
            0x4000,
            0x10
        },
        {
            4,
            DriveHardwareType::FDC177X,
            "FDC-177X",
            0,
            true,
            0x6000,
            0x04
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

bool D1581::getHardwareMechanismDebug(uint32_t hardwareId, DriveMechanismDebugView& view) const
{
    // The 1581 has one floppy mechanism.
    if (hardwareId != 5)
        return false;

    view = DriveMechanismDebugView{};

    view.mechanismId = 0;
    view.name = "FLOPPY-0";

    // Disk information
    view.diskInserted = diskLoaded;

    view.diskPath = diskLoaded ? loadedDiskName : std::string{};

    // Motor and head position
    view.motorOn = motorOn;

    view.track = currentTrack;
    view.sector = currentSector;

    // The 1581 is double-sided.
    view.hasSide = true;
    view.side = currentSide & 0x01;

    // Write protection
    view.hasWriteProtect = true;
    view.writeProtected = diskWriteProtected;

    // The 1581 uses an FDC177x with MFM encoding.
    // It does not use the GCR mechanism fields.
    view.hasGCR = false;
    view.hasHalfTrack = false;
    view.hasStepperPhase = false;

    // These details are not exposed through the
    // mechanism debug interface.
    view.hasDiskSignals = false;
    view.hasDataLatches = false;
    view.hasDirtyState = false;

    return true;
}

CPU* D1581::getHardwareCPU(uint32_t id)
{
    if (id == 0)
        return &driveCPU;

    return nullptr;
}

CPUBus* D1581::getHardwareBus(uint32_t id)
{
    if (id == 1)
        return &d1581Bus;

    return nullptr;
}

bool D1581::getDriveCPUContext(uint32_t cpuId, DriveCPUContext& context)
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

DriveCIABase* D1581::getHardwareCIA(uint32_t id)
{
    if (id == 3)
        return &d1581mem.getCIA();

    return nullptr;
}

DriveFDCBase* D1581::getHardwareFDC(uint32_t id)
{
    if (id == 4)
        return &d1581mem.getFDC();

    return nullptr;
}

bool D1581::debugStepCPU(uint32_t cpuId)
{
    if (cpuId != 0)
        return false;

    executeCPUCycle();

    return true;
}

DriveStepResult D1581::debugStepInstruction(uint32_t cpuId)
{
    if (cpuId != 0)
        return DriveStepResult::InvalidCPU;

    constexpr uint32_t MAX_STEP_CYCLES = 10000;

    uint32_t cyclesExecuted = 0;

    // Finish any instruction already in progress.
    while (!driveCPU.isAtInstructionBoundary())
    {
        if (++cyclesExecuted > MAX_STEP_CYCLES)
            return DriveStepResult::Stalled;

        executeCPUCycle();
    }

    // Start the next instruction.
    executeCPUCycle();
    ++cyclesExecuted;

    // Finish its remaining cycles.
    while (!driveCPU.isAtInstructionBoundary())
    {
        if (++cyclesExecuted > MAX_STEP_CYCLES)
            return DriveStepResult::Stalled;

        executeCPUCycle();
    }

    return DriveStepResult::Completed;
}
