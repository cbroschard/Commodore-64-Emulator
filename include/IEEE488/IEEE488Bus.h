// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef IEEE488BUS_H
#define IEEE488BUS_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>
#include "StateReader.h"
#include "StateWriter.h"

class Drive;
class IEEE488Device;

class IEEE488Bus
{
    public:
        using DeviceId = uint32_t;

        IEEE488Bus();
        ~IEEE488Bus();

        struct BusState
        {
            bool dav = true;
            bool nrfd = true;
            bool ndac = true;
            bool atn = true;
            bool eoi = true;
            bool ifc = true;
            bool ren = true;
            bool srq = true;

            uint8_t dio = 0xFF;

            bool operator==(const BusState&) const = default;
        };

        // Save/load state
        void saveState(StateWriter& wrtr) const;
        bool loadState(StateReader& rdr, uint32_t version);

        void reset();

        void tick(uint32_t cycles);
        void setHostCpuHz(double hz);

        // Controller Management
        bool attachController(DeviceId id);

        // Device Management
        bool attachDevice(DeviceId id, IEEE488Device* device);
        void detachDevice(DeviceId id);
        bool registerDrive(DeviceId id, Drive* drive);
        bool isDeviceAttached(DeviceId id) const;

        enum class Signal
        {
            DAV,
            NRFD,
            NDAC,
            ATN,
            EOI,
            IFC,
            REN,
            SRQ
        };

        bool setSignal(DeviceId id, Signal signal, bool level);
        bool getSignal(Signal signal) const;

        bool setDIO(DeviceId id, uint8_t value);
        uint8_t getDIO() const;

        void recalcAndNotify();
        void dispatchPendingChanges();

        // ML Monitor API
        struct PhysicalSnapshot
        {
            // Resolved IEEE-488 signals
            bool atn = true;
            bool dav = true;
            bool nrfd = true;
            bool ndac = true;
            bool eoi = true;
            bool ifc = true;
            bool ren = true;
            bool srq = true;

            uint8_t dio = 0xFF;

            // Bus participants
            size_t controllerCount = 0;
            size_t deviceCount = 0;
            size_t driveCount = 0;

            // Pending bus events
            size_t pendingTransitionCount = 0;
        };

        struct RegisteredDrive
        {
            DeviceId participantId = 0;
            Drive* drive = nullptr;
        };

        std::vector<RegisteredDrive> getRegisteredDrives() const;

        PhysicalSnapshot snapshotPhysical() const;
        std::string debugPhysicalSnapshotString() const;

        Drive* getDrive(DeviceId id) const;
        Drive* getDriveWithBreakpointHit() const;
        Drive* getDriveWithWatchpointHit() const;

    private:
        struct AttachedDevice
        {
            DeviceId id = 0;
            IEEE488Device* device = nullptr;
            Drive* drive = nullptr;

            // Fractional drive clock accumulator.
            double cycleAccumulator = 0.0;

            uint8_t dio = 0xFF;

            bool dav  = true;
            bool nrfd = true;
            bool ndac = true;
            bool atn  = true;
            bool eoi  = true;
            bool ifc  = true;
            bool ren  = true;
            bool srq  = true;
        };

        struct BusTransition
        {
            BusState oldState;
            BusState newState;
        };

        std::deque<BusTransition> pendingTransitions;

        bool dispatchingChanges = false;

        std::vector<AttachedDevice> devices;

        uint8_t dio; // 8 data lines dio1-dio8

        bool dav;   // Data valid
        bool nrfd;  // Not ready for data
        bool ndac;  // Not data accepted
        bool atn;   // Attention
        bool eoi;   // End or idnetify
        bool ifc;   // Interface clear
        bool ren;   // Remote enable
        bool srq;   // Service request

        double hostCpuHz;

        void resolveSignals();
        AttachedDevice* findDevice(DeviceId id);

        // Restore resolved signal levels without
        // generating new bus transitions.
        void resolveSignalsWithoutNotification();

        BusState captureState() const;
};

#endif // IEEE488BUS_H
