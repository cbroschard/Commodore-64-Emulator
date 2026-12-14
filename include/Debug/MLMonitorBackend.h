// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MLMONITORBACKEND_H
#define MLMONITORBACKEND_H

#include "Computer.h"
#include "Debug/CommandUtils.h"
#include "Drive/Drive.h"

class InputManager;
class Printer;
class SIDController;

class MLMonitorBackend
{
    public:
        MLMonitorBackend();
        virtual ~MLMonitorBackend();

        // Pointer functions
        inline void attachBusInstance(Bus* c64Bus) { this->c64Bus = c64Bus; }
        inline void attachCartridgeInstance(Cartridge* cart) { this->cart = cart; }
        inline void attachCassetteInstance(Cassette* cass) { this->cass = cass; }
        inline void attachCIA1Instance(CIA1* cia1) { this->cia1 = cia1; }
        inline void attachCIA2Instance(CIA2* cia2) { this->cia2 = cia2; }
        inline void attachComputerInstance(Computer* host) { this->host = host; }
        inline void attachCPUInstance(CPU* cpu) { this->cpu = cpu; }
        inline void attachCPUBusInstance(CPUBus* bus) { this->bus = bus; }
        inline void attachDataBusLatchInstance(DataBusLatch* dataBusLatch) { this->dataBusLatch = dataBusLatch; }
        inline void attachExecutionHistoryInstance(ExecutionHistory* executionHistory) { this->executionHistory = executionHistory; }
        inline void attachInputManagerInstance(InputManager* inputMgr) { this->inputMgr = inputMgr; }
        inline void attachIRQLineInstance(IRQLine* irq) { this->irq = irq; }
        inline void attachIECBusInstance(IECBus* iecBus) { this->iecBus = iecBus; }
        inline void attachIEEE488BusInstance(IEEE488Bus* ieee488Bus) { this->ieee488Bus = ieee488Bus; }
        inline void attachKeyboardInstance(Keyboard* keyb) { this->keyb = keyb; }
        inline void attachPLAInstance(PLA* pla) { this->pla = pla; }
        inline void attachREUInstance(REU* reu) { this->reu = reu; }
        inline void attachSIDInstance(SIDManager* sid) { this->sid = sid; }
        inline void attachSIDControllerInstance(SIDController* sidController) { this->sidController = sidController; }
        inline void attachSwiftLinkInstance(SwiftLink* swiftLink) { this->swiftLink = swiftLink; }
        inline void attachTurbo232Instance(Turbo232* turbo232) { this->turbo232 = turbo232; }
        inline void attachUserPortInstance(UserPort* userPort) { this->userPort = userPort; }
        inline void attachVICInstance(Vic* vic) { this->vic = vic; }

         using CPUState = CPU::CPUState;

        // ML Monitor Cartridge methods
        inline Cartridge* getCart() { return cart; }
        void detachCartridge();
        bool getCartridgeAttached();

        // ML Monitor Cassette methods
        inline std::string dumpTapeDebug(size_t count) const { return cass ? cass->dumpPulses(count) : "CASSETTE not attached\n"; }
        inline bool selectT64Entry(size_t index) { return cass && cass->isT64() ? cass->selectT64Entry(index) : false; }
        std::string dumpT64Entries() const;
        bool loadSelectedT64Entry();

        // ML Monitor CIA1 Register Dumps
        inline std::string dumpCIA1Regs() const { return cia1 ? cia1->dumpRegisters("all") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1Ports() const { return cia1 ? cia1->dumpRegisters("port") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1Timers() const { return cia1 ? cia1->dumpRegisters("timer") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1TOD() const { return cia1 ? cia1->dumpRegisters("tod") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1ICR() const { return cia1 ? cia1->dumpRegisters("icr") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1Serial() const { return cia1 ? cia1->dumpRegisters("serial") : "CIA1 not attached\n"; }
        inline std::string dumpCIA1Mode() const { return cia1 ? cia1->dumpRegisters("mode") : "CIA1 not attached\n"; }

        // ML Monitor CIA2 Register Dumps
        inline std::string dumpCIA2Regs() const { return cia2 ? cia2->dumpRegisters("all") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2Ports() const { return cia2 ? cia2->dumpRegisters("port") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2Timers() const { return cia2 ? cia2->dumpRegisters("timer") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2TOD() const { return cia2 ? cia2->dumpRegisters("tod") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2ICR() const { return cia2 ? cia2->dumpRegisters("icr") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2Serial() const { return cia2 ? cia2->dumpRegisters("serial") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2VICBanks() const { return cia2 ? cia2->dumpRegisters("vic") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2IEC() const { return cia2 ? cia2->dumpRegisters("iec") : "CIA2 not attached\n"; }
        inline std::string dumpCIA2IECSnapshot() const { return cia2 ? cia2->debugIECSnapshotString() : "CIA2 not attached\n"; }

        // ML Monitor Computer Methods
        void enterMonitor();
        void coldReset();
        void warmReset();

        // ML Monitor CPU Methods
        inline void cpuStepCycle() { if (host) host->tickCycle(); }
        inline CPUState getCPUState() const { return cpu ? cpu->getState() : CPUState{}; }
        inline uint8_t cpuGetSR() { return cpu ? cpu->getSR() : 0; }
        inline std::string getJamMode() const { return cpu ? jamModeToString() : "CPU not attached\n"; }
        inline uint8_t getOpCode(uint16_t PC) { return bus ? bus->peek(PC) : 0xFF; }
        inline uint16_t getPC() { return cpu ? cpu->getPC() : 0; }
        inline bool cpuIsBusArbEnabled() const { return cpu && cpu->isVICBusArbitrationEnabled(); }
        inline void cpuSetBusArbEnabled(bool enabled) { if (cpu) cpu->setVICBusArbitrationEnabled(enabled); }
        inline std::string cpuMicroOpStatus() const { return cpu ? cpu->dumpMicroOpStatus() : "CPU not attached\n"; }
        inline void cpuSetMicroOp(bool enable) { return cpu->setUseMicroOps(enable) ; }

        void setPC(uint16_t address);
        void cpuStepInstruction();
        std::string cpuAddressStatus() const;
        std::string cpuBranchStatus() const;
        std::string cpuInterruptStatus() const;
        std::string cpuIrqStatus() const;
        std::string cpuCycleStatus() const;
        std::string cpuJMPStatus() const;
        std::string cpuJSRStatus() const;
        std::string cpuPHAStatus() const;
        std::string cpuPHPStatus() const;
        std::string cpuPLAStatus() const;
        std::string cpuPLPStatus() const;
        std::string cpuRTIStatus() const;
        std::string cpuRTSStatus() const;
        std::string cpuStackStatus(int count) const;
        std::string cpuLastStatus() const;
        void setJamMode(const std::string& mode);

        // ML Monitor CPUBus
        inline CPUBus* getBus() { return bus; }
        inline const CPUBus* getBus() const { return bus; }

        // ML Monitor DataBusLatch
        inline const uint64_t* getDataBusLatchMaxObservedAge() const { return dataBusLatch ? dataBusLatch->getMaxObservedAge() : nullptr; }
        inline DataBusLatch::Driver getDataBusLatchLastDriver() const { return dataBusLatch ? dataBusLatch->getLastDriver()
            : DataBusLatch::Driver::None; }
        inline uint64_t getDataBusLatchLastUpdateCycle() const { return dataBusLatch ? dataBusLatch->getLastUpdateCycle() : 0; }
        inline uint8_t getDataBusLatchLatchedValue() const { return dataBusLatch ? dataBusLatch->getLatchedValue() : 0xFF; }
        inline uint64_t getDataBusLatchLastDrivenCycle(int bit) const { return dataBusLatch ? dataBusLatch->getLastDrivenCycle(bit) : 0; }
        inline void dataBusLatchClearDiagnostics() { if (dataBusLatch) dataBusLatch->clearDiagnostics(); }
        inline const char* dataBusLatchDriverToString(DataBusLatch::Driver driver) const { return DataBusLatch::driverToString(driver); }

        enum class DriveBusType
        {
            Auto,
            IEC,
            IEEE488
        };

        struct ResolvedDrive
        {
            Drive* drive = nullptr;
            DriveBusType busType = DriveBusType::Auto;
            int deviceNumber = -1;

            explicit operator bool() const
            {
                return drive != nullptr;
            }
        };

        ResolvedDrive resolveDrive(int deviceNumber, DriveBusType busType = DriveBusType::Auto) const;

        // ML Monitor Drives
        void dumpDriveList();
        void dumpDriveSummary(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveChip(int id, uint32_t chipId, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveCIA(int id);
        void dumpDriveCPU(int id, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);
        void driveCPUStep(int id, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0, bool instructionStep = false);
        void dumpDriveFDC(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveState(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveMemory(int id, uint16_t startAddress, uint16_t count, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);
        void dumpDriveVIA1(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveVIA2(int id, DriveBusType busType = DriveBusType::Auto);
        void driveExecutionHistory(int id, const std::string& option, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);

        // Drive mechanism disk management
        void mountDriveMechanism(int id, uint32_t mechanismId, const std::string& path, DriveBusType busType = DriveBusType::Auto);
        void unmountDriveMechanism(int id, uint32_t mechanismId, DriveBusType busType = DriveBusType::Auto);

        // Hardware discovery
        void dumpDriveHardware(int id, DriveBusType busType = DriveBusType::Auto);

        // ML Monitor Drive Breakpoints
        void addDriveBreakpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);
        void addDriveConditionalBreakpoint(int id, uint16_t address, Drive::DriveBreakpoint::Condition condition, uint8_t value,
            DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);
        void removeDriveBreakpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto, uint32_t cpuId = 0);
        void clearDriveBreakpoints(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveBreakpoints(int id, DriveBusType busType = DriveBusType::Auto);

        // ML Monitor Drive Watchpoints
        void addDriveReadWatchpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto);
        void addDriveWriteWatchpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto);
        void removeDriveReadWatchpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto);
        void removeDriveWriteWatchpoint(int id, uint16_t address, DriveBusType busType = DriveBusType::Auto);
        void clearDriveWatchpoints(int id, DriveBusType busType = DriveBusType::Auto);
        void dumpDriveWatchpoints(int id, DriveBusType busType = DriveBusType::Auto);

        // ML Monitor Execution History
        inline bool hasExecutionHistory() const { return executionHistory != nullptr; }
        inline bool isExecutionHistoryEnabled() const { return executionHistory != nullptr && executionHistory->isEnabled();}
        void setExecutionHistoryEnabled(bool enabled);
        void clearExecutionHistory();
        std::size_t getExecutionHistorySize() const;
        std::size_t getExecutionHistoryCapacity() const;
        std::vector<ExecutionHistoryEntry> getExecutionHistory(std::size_t count) const;

        // ML Monitor IEC Bus
        IECBus* getIECBus() const { return iecBus; }

        // ML Monitor IEEE-488 Bus
        inline IEEE488Bus* getIEEE488Bus() const { return ieee488Bus; }
        inline std::string dumpIEEE488Bus() const { return ieee488Bus ? ieee488Bus->debugPhysicalSnapshotString()
            : "IEEE-488 bus not attached\n"; }

        // Helper to check if irq is left on which is disruptive to normal operation
        inline bool irqForceActive() const { return irq && ( irq->getActiveSources() & IRQLine::MONITOR) != 0; }

        // ML Monitor IRQ
        struct IRQSnapshot
        {
            bool has = false;
            Vic::VICIRQSnapshot  vic;
            CIA1::CIAIRQSnapshot cia1;
            CIA2::CIAIRQSnapshot cia2;
        };

        inline bool irqLineActive() const { return irq && irq->isIRQActive(); }
        void irqForceOn();
        void irqForceOff();
        void irqDisableAll();
        void irqClearAll();
        void irqRestore();

        // ML Monitor per chip IRQ helpers
        inline uint8_t vicIER()  const { return vic ? vic->getIER() : 0; }
        inline uint8_t vicIFR()  const { return vic ? vic->getIFR() : 0; }
        inline bool    vicIRQ()  const { return vic && vic->irqLineActive(); }
        inline uint8_t cia1IER() const { return cia1 ? cia1->getIER() : 0; }
        inline uint8_t cia1IFR() const { return cia1 ? cia1->getIFR() : 0; }
        inline bool    cia1IRQ() const { return cia1 && cia1->irqLineActive(); }
        inline uint8_t cia2IER() const { return cia2 ? cia2->getIER() : 0; }
        inline uint8_t cia2IFR() const { return cia2 ? cia2->getIFR() : 0; }
        inline bool    cia2NMI() const { return cia2 && cia2->irqLineActive(); }
        inline void cpuCLI(){ return cpu->setCLI(); }
        inline void cpuSEI(){ return cpu->setSEI(); }
        inline void setVicIER(uint8_t m)  { if (vic)      vic->setIERExact(m & 0x0F); }
        inline void setCIA1IER(uint8_t m) { if (cia1) cia1->setIERExact(m & 0x1F); }
        inline void setCIA2IER(uint8_t m) { if (cia2) cia2->setIERExact(m & 0x1F); }

        // ML Monitor Light Pen Methods
        std::string dumpLightPenState() const;
        bool lightPenSetAttached(bool attached);
        bool lightPenSetPosition(int x, int y);
        bool lightPenSetPressed(bool pressed);

        // ML Monitor Memory methods
        inline uint8_t readRAM(uint16_t address) { return bus ? bus->peek(address) : 0xFF; };
        inline void writeRAM(uint16_t address, uint8_t value) { if (bus) bus->write(address, value); }
        inline void writeRAMDirect(uint16_t address, uint8_t value) {if (c64Bus) c64Bus->writeDirect(address, value); }

        // ML Monitor Mouse Methods
        std::string dumpMouseState(int port = 0) const;

        // Performance diagnostics
        std::string dumpPerformanceStats() const;
        bool resetPerformanceStats();

        // Component performance profiling
        bool startPerformanceProfiler();
        bool stopPerformanceProfiler();
        bool resetPerformanceProfiler();

        std::string dumpPerformanceProfiler() const;

        // ML Monitor PLA
        inline std::string plaGetState() { return pla ? pla->describeMode() : "PLA not attached\n"; }
        inline std::string plaGetAddressInfo(uint16_t address) { return pla ? pla->describeAddress(address) : "PLA not attached\n"; }

        // ML Monitor printer diagnostics
        void dumpPrinterList() const;
        void dumpPrinterStatus() const;
        void dumpPrinterROM() const;
        void dumpPrinterHead() const;
        void dumpPrinterModes() const;
        void dumpPrinterIEC() const;
        void dumpPrinterPaper() const;
        void dumpPrinterBuffer(std::size_t count = 64) const;

        // ML Monitor REU
        inline std::string reuClearRAM() { return reu ? reu->clearRAM() : "REU not attached\n"; }
        inline std::string reuDumpRAM(uint32_t address, uint32_t count) const { return reu ? reu->dumpRAM(address, count) : "REU not attached\n"; }
        inline std::string reuDumpRegs() const { return reu ? reu->dumpRegs() : "REU not attached\n"; }
        inline std::string reuDumpStatus() const { return reu ? reu->dumpStatus() : "REU not attached\n"; }
        inline std::string reuFillRAM(uint32_t address, uint32_t count, uint8_t value) { return reu ? reu->fillRAM(address, count, value) : "REU not attached\n"; }
        inline std::string reuIRQ() const { return reu ? reu->dumpIRQStatus() : "REU not attached\n"; }
        inline std::string reuPeekRAM(uint32_t address) const { return reu ? reu->peekRAM(address) : "REU not attached\n"; }
        inline std::string reuPokeRAM(uint32_t address, uint8_t value) const { return reu ? reu->pokeRAM(address, value) : "REU not attached\n"; }
        inline std::string reuSelfTest() { return reu ? reu->selfTest() : "REU not attached\n"; }

        // ML Monitor SID Register Dumps
        std::string dumpSIDRegs(uint8_t id = 0) const;
        std::string dumpSIDVoice1(uint8_t id = 0) const;
        std::string dumpSIDVoice2(uint8_t id = 0) const;
        std::string dumpSIDVoice3(uint8_t id = 0) const;
        std::string dumpSIDVoices(uint8_t id = 0) const;
        std::string dumpSIDFilter(uint8_t id = 0) const;
        std::string dumpSIDPot(uint8_t id = 0) const;
        std::string dumpSIDAudio(uint8_t id = 0) const;
        std::string dumpSIDCutoffTable(uint8_t id = 0) const;
        std::string dumpSIDList() const;

        // ML Monitor SID Management
        bool addSID(uint8_t id, uint16_t address, SIDModel model);
        bool removeSID(uint8_t id);
        bool setSIDEnabled(uint8_t id, bool enabled);
        bool setSIDModel(uint8_t id, SIDModel model);
        bool setSIDAddress(uint8_t id, uint16_t address);
        bool setSIDVolume(uint8_t id, uint8_t volume);
        bool setSIDPanning(uint8_t id, int8_t panning);
        bool setSIDMuted(uint8_t id, bool muted);

        bool resetSIDAudioStats(uint8_t id = 0);

        // ML Monitor SID helpers
        inline bool isSIDInstalled(uint8_t id) const { return sid && sid->getSID(id) != nullptr; }

        // ML Monitor SwiftLink
        inline std::string swiftLinkDebug(const std::string& subCommand) const
            { return swiftLink ? swiftLink->dumpDebugOutput(subCommand) : "SwiftLink: Disabled"; }

        // ML Monitor Turbo232
        inline std::string turbo232Debug(const std::string& subCommand) const
            { return turbo232 ? turbo232->dumpDebugOutput(subCommand) : "Turbo232: Disabled"; }

        // ML Monitor User Port
        inline std::string dumpUserPort() const { return userPort ? userPort->debugString() : "User Port not attached\n"; }
        inline std::string dumpUserPortRS232() const { return userPort ? userPort->debugRS232String() : "User Port not attached\n"; }
        inline std::string selfTestUserPortRS232 (uint8_t value, RS232Device::Parity parity)
                                                 { return userPort ? userPort->selfTestRS232(value, parity) : "User Port not attached\n"; }
        inline std::string selfTestUserPortRS232Multi() { return userPort ? userPort->selfTestRS232Multi() : "User Port not attached\n"; }
        inline std::string selfTestUserPortRS232Formats() { return userPort ? userPort->selfTestUserPortRS232Formats()
                                                            : "User Port not attached\n"; }
        inline std::string selfTestUserPortRS232FlowControl() { return userPort ? userPort->selfTestUserPortRS232FlowControl()
                                                                : "User Port not attached\n"; }
        inline std::string selfTestUserPortRS232Errors() { return userPort ? userPort->selfTestUserPortRS232Errors() : "User Port not attached\n"; }

        // ML Monitor VIC-II methods
        inline Vic* getVic() const { return vic; }
        inline std::string vicGetModeName() { return vic ? vic->decodeModeName() : "VIC not attached\n"; }
        inline std::string getCurrentVICBanks() { return vic ? vic->getVICBanks() : "VIC not attached\n"; }
        inline int getCurrentRaster() { return vic ? vic->getCurrentRaster() : 0; }
        inline std::string vicDumpRasterPixelCompositionDebug(int raster, int x0, int x1) const { return vic ?
                                                                    vic->dumpRasterPixelCompositionDebug(raster, x0, x1) : "VIC not available"; }
        inline std::string vicDumpBusArbitrationLine(int raster) const { return vic ? vic->dumpBusArbitrationLine(raster) : "VIC not available"; }

        std::string vicDumpBackgroundRowDebug(int raster) const;
        std::string vicDumpBackgroundCellDebug(int raster, int col) const;
        std::string vicDumpAllRasterEvents() const;
        std::string vicDumpRasterEventsSummary() const;
        std::string vicDumpRasterEvents(int raster) const;
        std::string vicDumpRasterRowState(int raster) const;
        std::string VicDumpBadlineTimelineAroundRaster(int centerRaster) const;
        std::string vicDumpBorderWindowAroundCurrentRaster() const;
        std::string vicDumpBorderWindowAroundRaster(int centerRaster) const;
        std::string vicDumpRasterFetchMap(int raster) const;
        std::string vicDumpSpriteDmaState() const;
        std::string vicDumpCurrentCycleDebug() const;
        std::string vicDumpCycleDebugFor(int raster, int cycle) const;
        std::string vicDumpRegs(const std::string& group) const;
        std::string vicDumpBadlineState() const;
        std::string vicDumpBorderState() const;
        std::string vicDumpMemory(uint16_t address, int count) const;
        void vicFFRaster(int targetRaster);

    private:
        // Non-owning pointers
        CPUBus* bus;
        Bus* c64Bus;
        Cartridge* cart;
        Cassette* cass;
        CIA1* cia1;
        CIA2* cia2;
        Computer* host;
        CPU* cpu;
        DataBusLatch* dataBusLatch;
        ExecutionHistory* executionHistory;
        IECBus* iecBus;
        IEEE488Bus* ieee488Bus;
        InputManager* inputMgr;
        IRQLine* irq;
        Keyboard* keyb;
        PLA* pla;
        REU* reu;
        SIDManager* sid;
        SIDController* sidController;
        SwiftLink* swiftLink;
        Turbo232* turbo232;
        UserPort* userPort;
        Vic* vic;

        // ML Monitor IRQ snapshot
        IRQSnapshot snapshot;

        // Helpers
        std::string jamModeToString() const;
        std::string decodeDriveStatus(Drive::DriveStatus status);
        const Printer* resolvePrinter() const;

        inline SID* getSID(uint8_t id = 0) const { return sid ? sid->getSID(id) : nullptr; }

};

#endif // MLMONITORBACKEND_H
