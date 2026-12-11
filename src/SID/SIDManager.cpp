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

SIDManager::SIDManager(double sampleRate, VideoMode mode) :
    cia1(nullptr),
    controlPort1(nullptr),
    controlPort2(nullptr),
    cpu(nullptr),
    dataBus(nullptr),
    traceMgr(nullptr),
    vicII(nullptr),
    sampleRate(sampleRate),
    mode(mode)
{
    SIDConfig primarySID;

    if (!std::isfinite(sampleRate) || sampleRate <= 0.0)
        throw std::invalid_argument("Invalid SID sample rate!");

    if (!addSID(primarySID))
        throw std::runtime_error("Unable to create primary SID!");
}

SIDManager::~SIDManager() = default;

void SIDManager::attachCIA1Instance(CIA1* cia1)
{
    this->cia1 = cia1;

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

void SIDManager::attachCPUInstance(CPU* cpu)
{
    this->cpu = cpu;

    for (auto& instance : sidInstances)
        instance.chip->attachCPUInstance(cpu);
}

void SIDManager::attachDataBusLatchInstance(DataBusLatch* dataBusLatch)
{
    this->dataBus = dataBusLatch;

    for (auto& instance : sidInstances)
        instance.chip->attachDataBusLatchInstance(dataBus);
}

void SIDManager::attachTraceManagerInstance(TraceManager* traceMgr)
{
    this->traceMgr = traceMgr;

    for (auto& instance : sidInstances)
        instance.chip->attachTraceManagerInstance(traceMgr);
}

void SIDManager::attachVICInstance(Vic* vicII)
{
    this->vicII = vicII;

    for (auto& instance : sidInstances)
        instance.chip->attachVICInstance(vicII);
}

void SIDManager::reset()
{
    // Reset all SID chips
    for (auto& instance : sidInstances)
        instance.chip->reset();
}

void SIDManager::tick(uint32_t cycles)
{
    // Advance all SID Chips
    for (auto& instance : sidInstances)
    {
        if (instance.config.enabled)
            instance.chip->tick(cycles);
    }
}

uint8_t SIDManager::read(uint16_t address)
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        return instance->chip->readRegister(normalizedAddress);

    return 0xFF;
}

void SIDManager::write(uint16_t address, uint8_t value)
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        instance->chip->writeRegister(normalizedAddress, value);
}

uint8_t SIDManager::peek(uint16_t address) const
{
    const uint16_t normalizedAddress = normalizeAddress(address);

    auto* instance = resolveSID(address);

    if (instance)
        return instance->chip->peekRegister(normalizedAddress);

    return 0xFF;
}

bool SIDManager::addSID(const SIDConfig& config)
{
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

void SIDManager::setMode(VideoMode mode)
{
    this->mode = mode;

    for (auto& instance : sidInstances)
        instance.chip->setMode(mode);
}

void SIDManager::setSampleRate(double sampleRate)
{
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0)
        throw std::invalid_argument("Invalid SID sample rate!");

    this->sampleRate = sampleRate;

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
    for (auto& instance : sidInstances)
    {
        if (instance.config.baseAddress == address)
            return false;
    }

    return true;
}

SIDManager::SIDInstance* SIDManager::findSIDInstance(uint8_t id)
{
    for (auto& instance : sidInstances)
        if (instance.config.id == id)
            return &instance;

    return nullptr;
}

const SIDManager::SIDInstance* SIDManager::findSIDInstance(uint8_t id) const
{
    for (auto& instance : sidInstances)
        if (instance.config.id == id)
            return &instance;

    return nullptr;
}
