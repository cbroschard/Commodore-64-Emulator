// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "ControlPort/ControlPort.h"
#include "ControlPort/ControlPortDevice.h"
#include <stdexcept>

ControlPort::ControlPort(int portNumber) :
    device(nullptr),
    port(portNumber),
    outputLatch(0x1F),
    outputDDR(0x00)
{
    if (portNumber != 1 && portNumber != 2)
        throw std::invalid_argument("Control port must be either 1 or 2!");
}

ControlPort::~ControlPort() = default;

void ControlPort::saveDeviceState(StateWriter& wrtr) const
{
    if (device)
        device->saveState(wrtr);
}

bool ControlPort::loadDeviceState(StateReader& rdr)
{
    if (!device)
        return true;

    return device->loadState(rdr);
}

void ControlPort::attachDevice(ControlPortDevice* instance)
{
    device = instance;

    syncDeviceOutputs();
}

void ControlPort::detachDevice()
{
    device = nullptr;
}

ControlPortDevice* ControlPort::getDevice() const
{
    return device;
}

bool ControlPort::hasDevice() const
{
    return device != nullptr;
}

ControlPortDeviceType ControlPort::getDeviceType() const
{
    if (!device)
        return ControlPortDeviceType::None;

    return device->getDeviceType();
}

int ControlPort::getPort() const
{
    return port;
}

uint8_t ControlPort::readDigital() const
{
    if (!device)
        return 0xFF;

    // Only bits 0-4 represent digital control port signals
    return static_cast<uint8_t>((device->readDigital() & 0x1F) | 0xE0);
}

uint8_t ControlPort::readPotX() const
{
    return device ? device->readPotX() : 0xFF;
}

uint8_t ControlPort::readPotY() const
{
    return device ? device->readPotY() : 0xFF;
}

void ControlPort::portChanged(uint8_t value, uint8_t ddr)
{
    // Cache the current CIA output signals,
    // even when no peripheral is attached.
    outputLatch = static_cast<uint8_t>(value & 0x1F);
    outputDDR = static_cast<uint8_t>(ddr & 0x1F);

    // Synchronize the attached peripheral.
    syncDeviceOutputs();
}

void ControlPort::tick(uint32_t cyclesElapsed)
{
    if (device)
        device->tick(cyclesElapsed);
}

void ControlPort::reset()
{
    if (device)
        device->reset();

    syncDeviceOutputs();
}

void ControlPort::syncDeviceOutputs()
{
    if (device)
        device->portChanged(outputLatch, outputDDR);
}

uint8_t ControlPort::getOutputLatch() const
{
    return outputLatch;
}

uint8_t ControlPort::getOutputDDR() const
{
    return outputDDR;
}
