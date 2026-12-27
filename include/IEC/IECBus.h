// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef IECBus_H
#define IECBus_H

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "IEC/IECTypes.h"
#include "Peripheral.h"
#include "StateReader.h"
#include "StateWriter.h"

class CIA2;
class IECDevice;

class IECBus
{
    public:
        IECBus();
        virtual ~IECBus();

        // State of IEC bus
        enum class State {IDLE, ATTENTION, TALK, LISTEN, UNLISTEN, UNTALK} currentState;

        static constexpr size_t IEC_TRACE_CAPACITY = 16384;

        enum class TraceType
        {
            C64Read,
            C64Output,
            PeripheralClk,
            PeripheralData,
            BusChange,
            DriveCIARead,
            DriveCIAWrite
        };

        struct DeviceElectricalSnapshot
        {
            bool registered = false;
            bool hasIECDevice = false;

            bool legacyClkLow = false;
            bool legacyDataLow = false;
            bool legacyAtnLow = false;

            bool iecClkLow = false;
            bool iecDataLow = false;
            bool iecAtnLow = false;
        };

        struct TraceEntry
        {
            bool valid = false;

            TraceType type = TraceType::BusChange;

            uint64_t cpuCycle = 0;
            uint16_t pc = 0;

            int deviceNumber = -1;

            // Common event ordering
            uint64_t sequence = 0;

            // Resolved electrical levels
            bool atnHigh = true;
            bool clkHigh = true;
            bool dataHigh = true;
            bool srqHigh = true;

            // C64 output contributions
            bool c64AtnLow = false;
            bool c64ClkLow = false;
            bool c64DataLow = false;

            // Peripheral output contributions
            bool peripheralAtnLow = false;
            bool peripheralClkLow = false;
            bool peripheralDataLow = false;

            // C64 CIA2 registers
            bool c64PortValid = false;
            uint8_t c64PRA = 0;
            uint8_t c64DDRA = 0;

            // Drive CIA registers
            uint8_t drivePRB = 0;
            uint8_t driveDDRB = 0;
            uint8_t drivePins = 0;

            uint8_t value = 0;
        };

        struct PhysicalSnapshot
        {
            // Resolved wire levels. true = high/released, false = low/asserted.
            bool atnHigh  = true;
            bool clkHigh  = true;
            bool dataHigh = true;
            bool srqHigh  = true;

            // C64-side pull-low contributions.
            bool c64AtnLow  = false;
            bool c64ClkLow  = false;
            bool c64DataLow = false;

            // Any peripheral pull-low contribution.
            bool peripheralAtnLow  = false;
            bool peripheralClkLow  = false;
            bool peripheralDataLow = false;

            int peripheralAtnPullers  = 0;
            int peripheralClkPullers  = 0;
            int peripheralDataPullers = 0;

            State legacyState = State::IDLE;
            int legacyTalkerDevice = -1;
            int legacyListenerCount = 0;
        };

        DeviceElectricalSnapshot snapshotDeviceElectrical(int deviceNumber) const;
        PhysicalSnapshot snapshotPhysical() const;

        // Pointers
        inline void attachCIA2Instance(CIA2* instance) { cia2 = instance; }

        // State management
        void saveState(StateWriter& wrtr) const;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr);

        // Reset
        void reset();

        // Bus state getters
        inline bool getAtnLine() const { return busLines.atn; }
        inline bool getClkLine() const { return busLines.clk; }
        inline bool getDataLine() const { return busLines.data; }

        // Line state management
        void setClkLine(bool state); // CLK line state (via CIA1 Port B bit 7)
        void setDataLine(bool state); // C64 drives DATA line state (via CIA1 Port B bit 6)
        void setAtnLine(bool state);  // C64 drives ATN line state (via CIA2 Port A bit 3)
        void setSrqLine(bool state); // C64 drives SRQ line state

        void setC64IECOutputs(bool atnReleased, bool clkReleased, bool dataReleased);

        // Return value: true=high/released, false=low/asserted
        inline bool readDataLine() const { return busLines.data; } // Reads final DATA state (for CIA1 Port B bit 6 read)
        inline bool readClkLine() const { return busLines.clk; }   // Reads final CLK state (for CIA1 Port B bit 7 read)
        inline bool readAtnLine() const { return busLines.atn; }   // Reads final ATN state
        inline bool readSrqLine() const { return line_srqin; }  // Reads final SRQ state (for CIA2 Port A bit 2 read)

        // Peripheral Interaction (Called by Peripheral instances)
        void peripheralControlClk(IECDevice* device, bool state);
        void peripheralControlData(IECDevice* device, bool state);
        void peripheralControlAtn(IECDevice* device, bool state);
        void peripheralControlSrq(IECDevice* device, bool state);

        // Device registration
        bool registerDevice(int deviceNumber, Peripheral* peripheral, IECDevice* iecDevice);
        void unregisterDevice(int deviceNumber);

        // IEC commands
        void listen(int deviceNumber);
        void unListen(int deviceNumber);
        void talk(int deviceNumber);
        void unTalk(int deviceNumber);
        void secondaryAddress(uint8_t devNum, uint8_t sa);

        // Main emulation cycle
        void tick(uint64_t cyclesPassed);

        void setHostCpuHz(double hz);

        IECDevice* getIECDevice(int deviceNumber) const;
        std::map<int, Peripheral*> getRegisteredPeripherals() const;

        // ML Monitor Functions
        inline IECBusLines getBusLines() const { return busLines; }
        inline bool getSRQLine() const { return line_srqin; }
        inline bool getC64DrivesAtnLow() const { return c64DrivesAtnLow; }
        inline bool getC64DrivesClkLow() const { return c64DrivesClkLow; }
        inline bool getC64DrivesDataLow() const { return c64DrivesDataLow; }
        inline bool getPeripheralDrivesAtnLow() const { return peripheralDrivesAtnLow; }
        inline bool getPeripheralDrivesClkLow() const { return peripheralDrivesClkLow; }
        inline bool getPeripheralDrivesDataLow() const { return peripheralDrivesDataLow; }
        inline State getState() const { return currentState; }
        inline Peripheral* getCurrentTalker() const { return currentTalker; }
        inline const std::vector<Peripheral*>& getCurrentListeners() const { return currentListeners; }
        Peripheral* getDevice(int id) const;
        std::string debugPhysicalSnapshotString() const;
        Drive* getDriveWithBreakpointHit() const;
        Drive* getDriveWithWatchpointHit();

        // Logging
        inline const std::array<TraceEntry, IEC_TRACE_CAPACITY>& getTraceHistory() const { return traceHistory; }
        inline size_t getTraceWriteIndex() const { return traceWriteIndex; }
        inline size_t getTraceCount() const { return traceCount; }

        void recordC64Read(uint64_t cpuCycle, uint16_t pc, uint8_t value);
        void recordC64Output(uint64_t cpuCycle, uint16_t pc, uint8_t value, uint8_t ddra);
        void recordDriveCIARead(int deviceNumber, uint64_t cpuCycle, uint16_t pc, uint8_t value, uint8_t prb, uint8_t ddrb, uint8_t pins);
        void recordDriveCIAWrite(int deviceNumber, uint64_t cpuCycle, uint16_t pc, uint8_t value, uint8_t prb, uint8_t ddrb, uint8_t pins);
        void clearTraceHistory();

        // Compatibility helpers
        inline void setRomControlledIEC(bool enabled) { romControlledIEC = enabled; }
        inline bool isRomControlledIEC() const { return romControlledIEC; }

    private:
        // Non-owning pointers
        CIA2* cia2;
        Peripheral* currentTalker;

        struct RegisteredDevice
        {
            Peripheral* peripheral = nullptr;
            IECDevice* iecDevice = nullptr;
        };

        // Clock
        double hostCpuHz;
        std::map<Peripheral*, double> driveCycleAccumulators;

        // Internal state
        IECBusLines busLines;
        bool line_srqin; // SRQ Line state (true=high/false=inactive)
        bool c64DrivesSrqLow;  // C64-side output contribution

        // Driver intentions (true = intends to drive LOW)
        bool c64DrivesAtnLow;
        bool c64DrivesClkLow;
        bool c64DrivesDataLow;
        bool peripheralDrivesClkLow;
        bool peripheralDrivesDataLow;
        bool peripheralDrivesAtnLow;

        // IECDevice electrical contributions.
        std::map<IECDevice*, bool> iecDrivesClkLow;
        std::map<IECDevice*, bool> iecDrivesDataLow;
        std::map<IECDevice*, bool> iecDrivesAtnLow;

        bool lastClk;
        bool lastData;

        bool romControlledIEC;

        // Peripheral Tracking
        std::map<int, RegisteredDevice> registeredDevices;
        std::vector<Peripheral*> currentListeners;

        // Logging
        std::array<TraceEntry, IEC_TRACE_CAPACITY> traceHistory{};

        uint64_t traceSequence;
        size_t traceWriteIndex;
        size_t traceCount;

        // Helper Methods
        IECDevice* findIECDevice(int deviceNumber) const;
        Peripheral* findRegisteredPeripheral(const IECDevice* device) const;
        RegisteredDevice* findRegisteredDevice(int deviceNumber);
        int findDeviceNumber(const Peripheral* peripheral) const;
        const RegisteredDevice* findRegisteredDevice(int deviceNumber) const;
        void updateBusState();
        void updateSrqLine();  // Polls peripherals for SRQ status
        void recalcAndNotify();

        // Debug
        void debugDumpDevices(const char* tag);
        void recordTrace(TraceType type, uint64_t cpuCycle, uint16_t pc, int deviceNumber, uint8_t value);

};

#endif // IECBus_H
