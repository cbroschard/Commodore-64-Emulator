// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include "SID/SID.h"
#include "SID/SIDManager.h"

SIDManager::SIDManager(double initialSampleRate, VideoMode initialMode) :
    cia1(nullptr),
    controlPort1(nullptr),
    controlPort2(nullptr),
    cpu(nullptr),
    dataBus(nullptr),
    traceMgr(nullptr),
    vicII(nullptr),
    sampleRate(initialSampleRate),
    mode(initialMode)
{
    SIDConfig primarySID;

    if (!std::isfinite(initialSampleRate) || initialSampleRate <= 0.0)
        throw std::invalid_argument("Invalid SID sample rate!");

    if (!addSID(primarySID))
        throw std::runtime_error("Unable to create primary SID!");
}

SIDManager::~SIDManager() = default;

void SIDManager::attachCIA1Instance(CIA1* instance)
{
    cia1 = instance;

    auto* primary = getPrimarySID();

    if (!primary)
        return;

    primary->attachCIA1Instance(cia1);
}

void SIDManager::attachControlPort1Instance(ControlPort* port)
{
    this->controlPort1 = port;

    auto* primary = getPrimarySID();

    if (!primary)
        return;

    primary->attachControlPort1Instance(controlPort1);
}

void SIDManager::attachControlPort2Instance(ControlPort* port)
{
    this->controlPort2 = port;

    auto* primary = getPrimarySID();

    if (!primary)
        return;

    primary->attachControlPort2Instance(controlPort2);
}

void SIDManager::attachCPUInstance(CPU* instance)
{
    cpu = instance;

    for (auto& sidInstance : sidInstances)
        sidInstance.chip->attachCPUInstance(cpu);
}

void SIDManager::attachDataBusLatchInstance(DataBusLatch* instance)
{
    dataBus = instance;

    for (auto& sidInstance : sidInstances)
        sidInstance.chip->attachDataBusLatchInstance(dataBus);
}

void SIDManager::attachTraceManagerInstance(TraceManager* instance)
{
    traceMgr = instance;

    for (auto& sidInstance : sidInstances)
        sidInstance.chip->attachTraceManagerInstance(traceMgr);
}

void SIDManager::attachVICInstance(Vic* instance)
{
    vicII = instance;

    for (auto& sidInstance : sidInstances)
        sidInstance.chip->attachVICInstance(vicII);
}

void SIDManager::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("SIDM");
    wrtr.writeU32(1); // Version

    // Dump total # of SID chips
    wrtr.writeU8(static_cast<uint8_t>(sidInstances.size()));

    // Dump each attached SID
    for (auto& instance : sidInstances)
    {
        wrtr.writeU8(instance.config.id);
        wrtr.writeU8(static_cast<uint8_t>(instance.config.model));
        wrtr.writeU16(instance.config.baseAddress);
        wrtr.writeBool(instance.config.enabled);
        wrtr.writeU8(instance.config.volume);
        wrtr.writeI32(static_cast<int32_t>(instance.config.panning));
        wrtr.writeBool(instance.config.muted);
        instance.chip->saveState(wrtr);
    }

    wrtr.endChunk();
}

bool SIDManager::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "SIDM", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    // Validate version
    uint32_t ver = 0;

    if (!rdr.readU32(ver))                      { rdr.exitChunkPayload(chunk); return false; }
    if (ver != 1)                               { rdr.exitChunkPayload(chunk); return false; }

    // Restore installed SID count
    uint8_t count = 0;

    if (!rdr.readU8(count))                     { rdr.exitChunkPayload(chunk); return false; }
    if (count == 0 || count > MAX_SID_COUNT)    { rdr.exitChunkPayload(chunk); return false; }

    // Create a temporary SIDManager for restoring the saved state
    SIDManager restored(sampleRate, mode);

    // Remove the automatically constructed primary SID
    // This only affects the temporary manager
    restored.sidInstances.clear();

    // Restore each saved SID
    for (uint8_t i = 0; i < count; ++i)
    {
        SIDConfig config;

        // Restore SID ID
        if (!rdr.readU8(config.id))             { rdr.exitChunkPayload(chunk); return false; }

        // Restore SID model
        uint8_t model = 0;

        if (!rdr.readU8(model)) { rdr.exitChunkPayload(chunk); return false; }

        if (model != static_cast<uint8_t>(SIDModel::MOS6581) && model != static_cast<uint8_t>(SIDModel::MOS8580))
        {
            rdr.exitChunkPayload(chunk);
            return false;
        }

        config.model = static_cast<SIDModel>(model);

        // Restore SID configuration
        if (!rdr.readU16(config.baseAddress))   { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readBool(config.enabled))      { rdr.exitChunkPayload(chunk); return false; }
        if (!rdr.readU8(config.volume))         { rdr.exitChunkPayload(chunk); return false; }

        // Restore panning
        int32_t panning = 0;

        if (!rdr.readI32(panning))              { rdr.exitChunkPayload(chunk); return false; }

        if (panning < -100 || panning > 100)    { rdr.exitChunkPayload(chunk); return false; }

        config.panning = static_cast<int8_t>(panning);

        // Restore muted state
        if (!rdr.readBool(config.muted))        { rdr.exitChunkPayload(chunk); return false; }

        // Validate configuration and construct the SID
        if (!restored.addSID(config))           { rdr.exitChunkPayload(chunk); return false; }

        // Retrieve the newly constructed SID
        auto* chip = restored.getSID(config.id);

        if (!chip)                              { rdr.exitChunkPayload(chunk); return false; }

        // Restore the individual SID hardware payload
        if (!chip->loadState(rdr))              { rdr.exitChunkPayload(chunk); return false; }
    }

    // Ensure the save state contains a valid primary SID
    if (!restored.getPrimarySID())              { rdr.exitChunkPayload(chunk); return false; }

    // Reattach machine dependencies to the restored chips
    restored.attachCIA1Instance(cia1);
    restored.attachControlPort1Instance(controlPort1);
    restored.attachControlPort2Instance(controlPort2);
    restored.attachCPUInstance(cpu);
    restored.attachDataBusLatchInstance(dataBus);
    restored.attachTraceManagerInstance(traceMgr);
    restored.attachVICInstance(vicII);

    // Commit the restored SID instances
    sidInstances.swap(restored.sidInstances);

    rdr.exitChunkPayload(chunk);
    return true;
}

void SIDManager::reset()
{
    // Reset all SID chips
    for (auto& instance : sidInstances)
        instance.chip->reset();
}

void SIDManager::tick(uint32_t cycles)
{
    const bool bufferAudio = canBufferAudioFrame(cycles);

    // Advance all SID Chips
    for (auto& instance : sidInstances)
    {
        if (instance.config.enabled)
            instance.chip->tick(cycles, bufferAudio);
    }
}

void SIDManager::clearAudioBuffers()
{
    for (auto& instance : sidInstances)
        instance.chip->clearAudioBuffer();
}

void SIDManager::synchronizeAudioTiming()
{
    auto* primary = getPrimarySID();

    if (!primary)
        return;

    double cycleCounter = primary->getSIDCycleCounter();

    for (auto& instance : sidInstances)
        instance.chip->setSIDCycleCounter(cycleCounter);
}

SIDManager::StereoSample SIDManager::popStereoSample()
{
    StereoSample stereoSample;

    double totalLeftGain = 0.0;
    double totalRightGain = 0.0;

    const bool frameAvailable = getAudioBufferedSamples() > 0;

    for (auto& instance : sidInstances)
    {
        if (!instance.config.enabled)
            continue;

        double sample = frameAvailable ? instance.chip->popSample() : instance.chip->popUnderrunSample();

        if (instance.config.muted)
            continue;

        // Calculate volume
        double calculatedVolume = instance.config.volume / 100.0;
        sample *= calculatedVolume;

        // Calculate panning
        double calculatedPanning = instance.config.panning / 100.0;
        double leftGain = 1.0;
        double rightGain = 1.0;

        if (calculatedPanning < 0)
            rightGain += calculatedPanning;
        else if (calculatedPanning > 0)
             leftGain -= calculatedPanning;

        // Add gain
        stereoSample.left += sample * leftGain;
        stereoSample.right += sample * rightGain;

        totalLeftGain += calculatedVolume * leftGain;
        totalRightGain += calculatedVolume * rightGain;
    }

    double normalizationFactor = std::max(totalLeftGain, totalRightGain);

    if (normalizationFactor > 1.0)
    {
        stereoSample.left /= normalizationFactor;
        stereoSample.right /= normalizationFactor;
    }

    stereoSample.left = std::clamp(stereoSample.left, -1.0, 1.0);
    stereoSample.right = std::clamp(stereoSample.right, -1.0, 1.0);

    return stereoSample;
}

uint8_t SIDManager::readRegister(uint16_t address)
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        return instance->chip->readRegister(normalizedAddress);

    return 0xFF;
}

void SIDManager::writeRegister(uint16_t address, uint8_t value)
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        instance->chip->writeRegister(normalizedAddress, value);
}

uint8_t SIDManager::peekRegister(uint16_t address) const
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        return instance->chip->peekRegister(normalizedAddress);

    return 0xFF;
}

bool SIDManager::addSID(const SIDConfig& config)
{
    if (config.id >= MAX_SID_COUNT)
        return false;

    if (sidInstances.size() >= MAX_SID_COUNT)
        return false;

    if (!isValidAddress(config.baseAddress))
        return false;

    if (!isAddressAvailable(config.baseAddress))
        return false;

    if (config.model != SIDModel::MOS6581 && config.model != SIDModel::MOS8580)
        return false;

    if (config.volume > 100)
        return false;

    if (config.panning < -100 || config.panning > 100)
        return false;

    // Validate primary SID configuration
    if (config.id == PRIMARY_SID_ID)
    {
        if (config.baseAddress != PRIMARY_SID_ADDRESS || !config.enabled)
            return false;
    }
    else if (config.baseAddress == PRIMARY_SID_ADDRESS)
        return false;

    if (findSIDInstance(config.id))
        return false;

    // Create and store the new SID chip
    SIDInstance instance;
    instance.config = config;
    instance.chip = std::make_unique<SID>(sampleRate);
    instance.chip->setMode(mode);
    instance.chip->setSIDModel(config.model);

    // Primary SID dependencies only
    if (instance.config.id == PRIMARY_SID_ID)
    {
        instance.chip->attachCIA1Instance(cia1);
        instance.chip->attachControlPort1Instance(controlPort1);
        instance.chip->attachControlPort2Instance(controlPort2);
    }

    // Shared dependencies for all SID chips
    instance.chip->attachCPUInstance(cpu);
    instance.chip->attachDataBusLatchInstance(dataBus);
    instance.chip->attachTraceManagerInstance(traceMgr);
    instance.chip->attachVICInstance(vicII);

    instance.chip->reset();

    sidInstances.push_back(std::move(instance));

    return true;
}

bool SIDManager::removeSID(uint8_t id)
{
    if (id == PRIMARY_SID_ID)
        return false;

    auto it = std::find_if(sidInstances.begin(), sidInstances.end(),
    [id](const SIDInstance& instance)
    {
        return instance.config.id == id;
    });

    if (it == sidInstances.end())
        return false;

    sidInstances.erase(it);

    return true;
}

void SIDManager::setMode(VideoMode newMode)
{
    mode = newMode;

    for (auto& instance : sidInstances)
        instance.chip->setMode(mode);
}

void SIDManager::setSampleRate(double newSampleRate)
{
    if (!std::isfinite(newSampleRate) || newSampleRate <= 0.0)
        throw std::invalid_argument("Invalid SID sample rate!");

    sampleRate = newSampleRate;

    for (auto& instance : sidInstances)
        instance.chip->setSampleRate(sampleRate);
}

bool SIDManager::setSIDModel(uint8_t id, SIDModel model)
{
    if (model != SIDModel::MOS6581 && model != SIDModel::MOS8580)
        return false;

    auto* instance = findSIDInstance(id);
    if (!instance)
        return false;

    instance->chip->setSIDModel(model);
    instance->config.model = model;

    return true;
}

bool SIDManager::setSIDAddress(uint8_t id, uint16_t address)
{
    auto* instance = findSIDInstance(id);

    if (!instance)
        return false;

    if (id == PRIMARY_SID_ID)
        return address == PRIMARY_SID_ADDRESS;

    if (address == PRIMARY_SID_ADDRESS)
        return false;

    if (!isValidAddress(address))
        return false;

    if (instance->config.baseAddress != address && !isAddressAvailable(address))
        return false;

    instance->config.baseAddress = address;
    return true;
}

bool SIDManager::setSIDEnabled(uint8_t id, bool enabled)
{
    if (id == PRIMARY_SID_ID && !enabled)
        return false;

    auto* instance = findSIDInstance(id);

    if (!instance)
        return false;

    instance->config.enabled = enabled;
    return true;
}

bool SIDManager::setSIDVolume(uint8_t id, uint8_t volume)
{
    if (volume > 100)
        return false;

    auto* instance = findSIDInstance(id);

    if (!instance)
        return false;

    instance->config.volume = volume;

    return true;
}

bool SIDManager::setSIDPanning(uint8_t id, int8_t panning)
{
    if (panning < -100 || panning > 100)
        return false;

    auto* instance = findSIDInstance(id);

    if (!instance)
        return false;

    instance->config.panning = panning;

    return true;
}

bool SIDManager::setSIDMuted(uint8_t id, bool muted)
{
    auto* instance = findSIDInstance(id);

    if (!instance)
        return false;

    instance->config.muted = muted;

    return true;
}

bool SIDManager::handlesAddress(uint16_t address) const
{
    return resolveSID(address) != nullptr;
}

int SIDManager::getAudioBufferedSamples() const
{
    const auto* primary = getPrimarySID();

    if (!primary)
        return 0;

    int min = primary->getAudioBufferedSamples();

    for (const auto& instance : sidInstances)
    {
        if (!instance.config.enabled)
            continue;

        min = std::min(min, instance.chip->getAudioBufferedSamples());
    }

    return min;
}

SID* SIDManager::getSID(uint8_t id)
{
    auto* instance = findSIDInstance(id);

    if (instance)
        return instance->chip.get();

    return nullptr;
}

const SID* SIDManager::getSID(uint8_t id) const
{
    auto* instance = findSIDInstance(id);

    if (instance)
        return instance->chip.get();

    return nullptr;
}

SID* SIDManager::getPrimarySID()
{
    return getSID(PRIMARY_SID_ID);
}

const SID* SIDManager::getPrimarySID() const
{
    return getSID(PRIMARY_SID_ID);
}

const SIDManager::SIDConfig* SIDManager::getSIDConfig(uint8_t id) const
{
    auto* instance = findSIDInstance(id);

    if (instance)
        return &instance->config;

    return nullptr;
}

std::vector<SIDManager::SIDConfig> SIDManager::getSIDConfigs() const
{
    std::vector<SIDConfig> configList;
    configList.reserve(sidInstances.size());

    for (const auto& instance : sidInstances)
        configList.push_back(instance.config);

    return configList;
}

uint16_t SIDManager::normalizeAddress(uint16_t address) const
{
    return (address & (SID_REGISTER_COUNT - 1)) + PRIMARY_SID_ADDRESS;
}

const SIDManager::SIDInstance* SIDManager::resolveSID(uint16_t address) const
{
    for (auto& instance : sidInstances)
    {
        if (instance.config.enabled && address >= instance.config.baseAddress &&
            address <= instance.config.baseAddress + SID_REGISTER_COUNT - 1)
        {
            return &instance;
        }
    }

    if (address >= SID_MIRROR_START && address <= SID_MIRROR_END)
        return findSIDInstance(PRIMARY_SID_ID);

    return nullptr;
}

bool SIDManager::isValidAddress(uint16_t address) const
{
    // Ensure address is aligned to a 32-byte boundary
    if ((address & (SID_REGISTER_COUNT - 1)) != 0)
        return false;

    // Check supported SID address regions
    return ((address >= SID_MIRROR_START) && (address <= SID_MIRROR_END - (SID_REGISTER_COUNT - 1))) ||
           ((address >= SID_IO1_START) && (address <= SID_IO1_END - (SID_REGISTER_COUNT - 1))) ||
           ((address >= SID_IO2_START) && (address <= SID_IO2_END - (SID_REGISTER_COUNT - 1)));
}

bool SIDManager::isAddressAvailable(uint16_t address) const
{
    for (const auto& instance : sidInstances)
    {
        if (instance.config.baseAddress == address)
            return false;
    }

    return true;
}

SIDManager::SIDInstance* SIDManager::findSIDInstance(uint8_t id)
{
    for (auto& instance : sidInstances)
    {
        if (instance.config.id == id)
            return &instance;
    }

    return nullptr;
}

const SIDManager::SIDInstance* SIDManager::findSIDInstance(uint8_t id) const
{
    for (const auto& instance : sidInstances)

    {
        if (instance.config.id == id)
            return &instance;
    }

    return nullptr;
}

bool SIDManager::canBufferAudioFrame(uint32_t cycles) const
{
    size_t expectedSamples = 0;
    bool firstEnabledSID = true;

    for (const auto& instance : sidInstances)
    {
        if (!instance.config.enabled)
            continue;

        const size_t pendingSamples = instance.chip->getPendingAudioSamples(cycles);

        if (firstEnabledSID)
        {
            expectedSamples = pendingSamples;
            firstEnabledSID = false;
        }
        else if (pendingSamples != expectedSamples)
            return false;

        if (pendingSamples > 0)
        {
            const size_t freeSpace = instance.chip->getAudioBufferFreeSpace();

            if (pendingSamples > freeSpace)
                return false;
        }
    }

    return true;
}

bool SIDManager::isAudioTimingSynchronized() const
{
    auto* primary = getPrimarySID();

    if (!primary)
        return false;

    const double sidCycleCounter = primary->getSIDCycleCounter();

    constexpr double TIMING_TOLERANCE = 1e-9;

    for (const auto& instance : sidInstances)
    {
        if (!instance.config.enabled)
            continue;

        if (std::abs(sidCycleCounter - instance.chip->getSIDCycleCounter()) > TIMING_TOLERANCE)
            return false;
    }

    return true;
}
