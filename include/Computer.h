// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef COMPUTER_H
#define COMPUTER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include "Cartridge/ICartridgeHost.h"
#include "CPUTiming.h"
#include "MachineComponents.h"
#include "MachineRomConfig.h"
#include "MachineRunTimeState.h"
#include "Common/MediaError.h"
#include "Common/ROMManager.h"

// Forward declarations
class DebugManager;
class MLMonitor;
class ResetController;
class StateManager;
class UIBridge;

class Computer : public ICartridgeHost
{
    public:
        explicit Computer(const std::string& imguiConfigPath = "imgui.ini");
        ~Computer() noexcept;

        // State Management
        bool saveStateToFile(const std::string& path);
        bool loadStateFromFile(const std::string& path);

        // Cartridge Host Interface
        void requestWarmReset() override;
        void requestColdReset() override;
        void requestCartridgeNMI() override;

        // Main emulation loop
        bool boot();

        void tickCycle();

        // Performance diagnostics
        const PerformanceStats& getPerformanceStats() const;
        void resetPerformanceStats();

        // Component performance profiling
        void startPerformanceProfiler();
        void stopPerformanceProfiler();
        void resetPerformanceProfiler();

        const PerformanceProfiler& getPerformanceProfiler() const;

        double getTargetFPS() const;

        // Reset methods
        MediaLoadResult warmReset();
        MediaLoadResult coldReset();

        void setVideoMode(const std::string& mode);

        // SID configuration persistence
        bool loadSIDConfiguration(const std::string& filename);
        bool saveSIDConfiguration(const std::string& filename) const;

        // SID CHIP Management
        void setSIDModel(const std::string& model);

        bool addSID(const SIDManager::SIDConfig& config);
        bool removeSID(uint8_t id);

        bool setSIDEnabled(uint8_t id, bool enabled);
        bool setSIDModel(uint8_t id, SIDModel model);
        bool setSIDAddress(uint8_t id, uint16_t address);
        bool setSIDVolume(uint8_t id, uint8_t volume);
        bool setSIDPanning(uint8_t id, int8_t panning);
        bool setSIDMuted(uint8_t id, bool muted);

        // Attachments
        inline void setCartridgeAttached(bool flag) { if (components_.media) components_.media->setCartAttached(flag); }
        inline void setCartridgePath(const std::string& path) { if (components_.media) components_.media->setCartPath(path); }
        inline void setTapeAttached(bool flag) { if (components_.media) components_.media->setTapeAttached(flag); }
        inline void setTapePath(const std::string& path) { if (components_.media) components_.media->setTapePath(path); }
        inline void setPrgAttached(bool flag) { if (components_.media) components_.media->setPrgAttached(flag); }
        inline void setPrgPath(const std::string& path) { if (components_.media) components_.media->setPrgPath(path); }

        // Getters
        inline bool getCartridgeAttached() const { return components_.media ? components_.media->getState().cartAttached : false; }
        inline Joystick* getJoy1() { return components_.inputMgr ? components_.inputMgr->getJoy1() : nullptr; }
        inline Joystick* getJoy2() { return components_.inputMgr ? components_.inputMgr->getJoy2() : nullptr; }
        double getCPUClockHz() const override;

        // Game controls
        void setJoystickConfig(int port, const JoystickMapping& cfg);
        void setPaddlesConfig(int port, const PaddlesMapping& cfg);

        // Setters for C64 ROM locations
        inline void setKernalROM(const std::string& kernal) { roms_.kernalROM = kernal; }
        inline void setBASIC_ROM(const std::string& basic) { roms_.basicROM = basic; }
        inline void setCHAR_ROM(const std::string& character) { roms_.charROM = character; }

        // Setters for Drive model ROM locations
        void set1541LoROM(const std::string& loROM);
        void set1541HiROM(const std::string& hiROM);
        void set1571ROM(const std::string& rom);
        void set1581ROM(const std::string& rom);
        void set2031LoROM(const std::string& loROM);
        void set2031HiROM(const std::string& hiROM);
        void set4040FDCROM(const std::string& fdcROM);
        void set4040LoROM(const std::string& loROM);
        void set4040HiROM1(const std::string& hiROM);
        void set4040HiROM2(const std::string& hiROM);

        // Printer configuration
        void setMPS803ROM(const std::string& rom);

        // Expansion port devices
        void attachVirtualModem();
        void detachVirtualModem();

        bool isVirtualModemAttached() const;
        bool isVirtualModemOnline() const;

        void setRS232Baud(uint32_t baud);
        uint32_t getRS232Baud() const;

        void enableSwiftLink(uint16_t baseAddress);
        void disableSwiftLink();

        void enableSwiftLink();
        bool isSwiftLinkEnabled() const;

        void setSwiftLinkBaseAddress(uint16_t address);
        uint16_t getSwiftLinkBaseAddress() const;

        void attachSwiftLinkVirtualModem();
        void detachSwiftLinkVirtualModem();

        bool isSwiftLinkVirtualModemAttached() const;
        bool isSwiftLinkVirtualModemOnline() const;

        void enableTurbo232(uint16_t baseAddress);
        void disableTurbo232();

        void enableTurbo232();
        bool isTurbo232Enabled() const;

        void setTurbo232BaseAddress(uint16_t address);
        uint16_t getTurbo232BaseAddress() const;

        void attachTurbo232VirtualModem();
        void detachTurbo232VirtualModem();

        bool isTurbo232VirtualModemAttached() const;
        bool isTurbo232VirtualModemOnline() const;

        void setLogDirectory(const std::filesystem::path& path);
        void setROMDirectory(const std::filesystem::path& path);
        void setROMManagerPath(ROMType type, const std::string& path);

        // ML Monitor
        void enterMonitor();
        void stepInstruction();

    protected:

    private:
        // Video/CPU/SID mode setup
        SIDModel sidModel_ = SIDModel::MOS6581;
        VideoMode videoMode_ = VideoMode::NTSC;
        const CPUConfig* cpuCfg_ = &NTSC_CPU;

        // Graphics loop threading
        std::atomic<bool> running;

        std::atomic<bool> uiQuit;
        std::atomic<bool> uiPaused;

        // Bus priming
        bool pendingBusPrime;
        bool busPrimedAfterBoot;

        // Machine components
        MachineComponents components_;
        MachineRomConfig roms_;
        MachineRuntimeState runtime_;

        // Cartridge NMI
        bool cartridgeNMIPending;

        // Expansion port
        uint16_t swiftLinkBaseAddress;
        uint16_t turbo232BaseAddress;

        bool resumeAfterVicCycleBreakpoint;

        // Input attachments
        void setJoystickAttached(int port, bool flag);
        void setPaddlesAttached(int port, bool flag);

        // Wire all the components together
        void wireUp();
};

#endif // COMPUTER_H
