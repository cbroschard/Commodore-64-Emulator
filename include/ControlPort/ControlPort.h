// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef CONTROLPORT_H
#define CONTROLPORT_H

#include <cstdint>
#include "Common/ControlPortDeviceType.h"

class ControlPortDevice;
class StateReader;
class StateWriter;

class ControlPort
{
    public:
        explicit ControlPort(int portNumber);
        ~ControlPort();

        // Device save state
        void saveDeviceState(StateWriter& wrtr) const;
        bool loadDeviceState(StateReader& rdr);

        // Device management
        void attachDevice(ControlPortDevice* instance);
        void detachDevice();

        ControlPortDevice* getDevice() const;
        bool hasDevice() const;

        ControlPortDeviceType getDeviceType() const;

        // Port identification
        int getPort() const;

        // Digital input signals
        uint8_t readDigital() const;

        // Analog input signals
        uint8_t readPotX() const;
        uint8_t readPotY() const;

        // CIA output signal changes
        void portChanged(uint8_t value, uint8_t ddr);

        // Device processing
        void tick(uint32_t cyclesElapsed);
        void reset();

        // CIA output signal synchronization
        void syncDeviceOutputs();

        uint8_t getOutputLatch() const;
        uint8_t getOutputDDR() const;

    private:
        // Non-owning pointer
        ControlPortDevice* device;

        int port;

        // Cached CIA output signals
        uint8_t outputLatch;
        uint8_t outputDDR;
};

#endif // CONTROLPORT_H
