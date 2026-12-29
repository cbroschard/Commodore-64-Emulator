// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Computer.h"
#include "DebugManager.h"
#include "6502/Disassembler.h"
#include "MachineBuilder.h"
#include "MachineRomConfig.h"
#include "MachineComponents.h"
#include "MachineRunTimeState.h"
#include "MonitorController.h"
#include "ResetController.h"
#include "SID/SID.h"
#include "SID/SIDManager.h"
#include "StateManager.h"
#include "UIBridge.h"

MachineBuilder::MachineBuilder() = default;

MachineBuilder::~MachineBuilder() = default;

void MachineBuilder::assemble(Computer* host, MachineComponents& components, MachineRuntimeState& runtime, MachineRomConfig& roms)
{
    // Attach components to each other
    components.debug = std::make_unique<DebugManager>(runtime.uiPaused);

    components.debug->wireBackend(components.bus.get(), host, components.cart.get(), components.cass.get(), components.cia1.get(),
                                   components.cia2.get(), components.cpu.get(), components.bus.get(), components.dataBus.get(),
                                   components.executionHistory.get(), components.iecBus.get(), components.ieee488Bus.get(),
                                   components.inputMgr.get(), components.irq.get(), components.keyb.get(), components.pla.get(),
                                   components.reu.get(), components.sidController.get(), components.sid.get(),
                                   components.userPort.get(), components.vic.get());

    components.debug->wireTrace(components.cpu.get());

    components.bus->attachCassetteInstance(components.cass.get());
    components.bus->attachCartridgeInstance(components.cart.get());
    components.bus->attachCIA1Instance(components.cia1.get());
    components.bus->attachCIA2Instance(components.cia2.get());
    components.bus->attachCPUInstance(components.cpu.get());
    components.bus->attachCPU6510PortInstance(components.cpu6510Port.get());
    components.bus->attachDataBusLatchInstance(components.dataBus.get());
    components.bus->attachDebugManagerInstance(components.debug.get());
    components.bus->attachMemoryInstance(components.mem.get());
    components.bus->attachMonitorInstance(&components.debug->monitor());
    components.bus->attachPLAInstance(components.pla.get());
    components.bus->attachREUInstance(components.reu.get());
    components.bus->attachSIDInstance(components.sid.get());
    components.bus->attachSwiftLinkInstance(components.swiftLink.get());
    components.bus->attachTraceManagerInstance(&components.debug->trace());
    components.bus->attachTurbo232Instance(components.turbo232.get());
    components.bus->attachVICInstance(components.vic.get());

    components.cpu6510Port->attachPLAInstance(components.pla.get());
    components.cpu6510Port->attachCassetteInstance(components.cass.get());

    components.iecBus->attachCIA2Instance(components.cia2.get());

    components.cart->attachBusInstance(components.bus.get());
    components.cart->attachCPUInstance(components.cpu.get());
    components.cart->attachDataBusLatchInstance(components.dataBus.get());
    components.cart->attachIEEE488BusInstance(components.ieee488Bus.get());
    components.cart->attachHostInstance(host);
    components.cart->attachTraceManagerInstance(&components.debug->trace());
    components.cart->attachVicInstance(components.vic.get());

    components.cass->attachBusInstance(components.bus.get());

    components.cia1->attachBusInstance(components.bus.get());
    components.cia1->attachCassetteInstance(components.cass.get());
    components.cia1->attachCPUInstance(components.cpu.get());
    components.cia1->attachDataBusLatchInstance(components.dataBus.get());
    components.cia1->attachIRQLineInstance(components.irq.get());
    components.cia1->attachKeyboardInstance(components.keyb.get());
    components.cia1->attachTraceManagerInstance(&components.debug->trace());
    components.cia1->attachVicInstance(components.vic.get());

    components.userPortRS232Adapter->attachRS232DeviceInstance(components.rs232Device.get());

    components.userPort->attachDevice(components.userPortRS232Adapter.get());

    components.cia2->attachCPUInstance(components.cpu.get());
    components.cia2->attachDataBusLatchInstance(components.dataBus.get());
    components.cia2->attachIECBusInstance(components.iecBus.get());
    components.cia2->attachNMILineInstance(components.nmiLine.get());
    components.cia2->attachTraceManagerInstance(&components.debug->trace());
    components.cia2->attachUserPortInstance(components.userPort.get());
    components.cia2->attachVicInstance(components.vic.get());

    components.audioOutput->attachSIDInstance(components.sid.get());
    components.videoOutput->setMonitorOpenCallback([&components]() -> bool { return components.debug && components.debug->monitorController().isOpen();});

    components.keyb->attachNMILineInstance(components.nmiLine.get());

    components.inputMgr->attachCIA1Instance(components.cia1.get());
    components.inputMgr->attachKeyboardInstance(components.keyb.get());
    components.inputMgr->attachMonitorControllerInstance(&components.debug->monitorController());
    components.inputMgr->attachSIDInstance(components.sid.get());

    components.pla->attachCartridgeInstance(components.cart.get());
    components.pla->attachCPUInstance(components.cpu.get());
    components.pla->attachTraceManagerInstance(&components.debug->trace());
    components.pla->attachVICInstance(components.vic.get());

    components.reu->attachBusInstance(components.bus.get());
    components.reu->attachCPUInstance(components.cpu.get());
    components.reu->attachDataBusLatchInstance(components.dataBus.get());
    components.reu->attachIRQLineInstance(components.irq.get());

    components.cpu->attachCPUBusInstance(components.bus.get());
    components.cpu->attachDataBusLatchInstance(components.dataBus.get());
    components.cpu->attachExecutionHistoryInstance(components.executionHistory.get());
    components.cpu->attachVICInstance(components.vic.get());
    components.cpu->attachIRQLineInstance(components.irq.get());
    components.cpu->attachNMILineInstance(components.nmiLine.get());
    components.cpu->attachTraceManagerInstance(&components.debug->trace());
    components.cpu->setVICBusArbitrationEnabled(true);

    components.sid->attachCIA1Instance(components.cia1.get());
    components.sid->attachCPUInstance(components.cpu.get());
    components.sid->attachDataBusLatchInstance(components.dataBus.get());
    components.sid->attachTraceManagerInstance(&components.debug->trace());
    components.sid->attachVICInstance(components.vic.get());

    components.vic->attachBusInstance(components.bus.get());
    components.vic->attachCPUInstance(components.cpu.get());
    components.vic->attachDataBusLatchInstance(components.dataBus.get());
    components.vic->attachIVideoSinkInstance(components.videoOutput.get());
    components.vic->attachCIA2Instance(components.cia2.get());
    components.vic->attachIRQLineInstance(components.irq.get());
    components.vic->attachTraceManagerInstance(&components.debug->trace());

    components.media = std::make_unique<MediaManager>(components, host, roms.d1541LoROM, roms.d1541HiROM, roms.d1571ROM, roms.d1581ROM,
                                                      roms.d2031LoROM, roms.d2031HiROM, roms.d4040FDCROM, roms.d4040LoROM, roms.d4040HiROM1,
                                                      roms.d4040HiROM2, [&pendingBusPrime = runtime.pendingBusPrime,
                                                      &busPrimedAfterBoot = runtime.busPrimedAfterBoot]()
                                                       { if (!busPrimedAfterBoot) pendingBusPrime = true; },
                                                       [host]() { return host->coldReset(); });

    if (components.media) components.media->setVideoMode(runtime.videoMode);

    components.inputRouter = std::make_unique<InputRouter>(
                                                            runtime.uiPaused,
                                                            &components.debug->monitorController(),
                                                            components.inputMgr.get(),
                                                            components.media.get(),

                                                            [&components]()
                                                            {
                                                                if (components.ui)
                                                                    components.ui->enqueueCommand(
                                                                        UiCommand::Type::WarmReset);
                                                            },

                                                            [&components]()
                                                            {
                                                                if (components.ui)
                                                                    components.ui->enqueueCommand(
                                                                        UiCommand::Type::ColdReset);
                                                            },

                                                            [&components]()
                                                            {
                                                                if (components.uiBridge)
                                                                    components.uiBridge->toggleManualPause();
                                                            }
                                                        );

    components.resetCtl = std::make_unique<ResetController>(*components.audioOutput, *components.bus, *components.cpu, *components.cpu6510Port,
                                                            *components.dataBus, *components.ieee488Bus, *components.mem, *components.pla,
                                                            *components.reu, *components.cia1, *components.cia2, *components.vic,
                                                            *components.sid, *components.iecBus, *components.inputMgr, *components.cart,
                                                            *components.userPort, components.media.get(), roms.basicROM, roms.kernalROM,
                                                            roms.charROM, runtime.videoMode, runtime.sidModel, runtime.cpuCfg);

    components.uiBridge = std::make_unique<UIBridge>(*components.ui, *components.expansionManager.get(), components.media.get(),
                                                      components.inputMgr.get(), runtime.uiPaused, runtime.running,
                                                      [host](const std::string& p) { return host->saveStateToFile(p); },
                                                      [host](const std::string& p) { return host->loadStateFromFile(p); },
                                                      [host]() { return host->warmReset(); }, [host]() { return host->coldReset(); },
                                                      [host](const std::string& mode) { host->setVideoMode(mode); },
                                                      [host]() { host->enterMonitor(); }, [host]() { host->stepInstruction(); },
                                                      [&videoMode = runtime.videoMode]() -> bool { return videoMode == VideoMode::PAL; },
                                                      [&components]() -> bool
                                                      {
                                                          return components.debug && components.debug->monitorController().isOpen();
                                                      },
                                                      [&components]() -> std::vector<EmulatorUI::SIDConfigView>
                                                      {
                                                          std::vector<EmulatorUI::SIDConfigView> views;

                                                          if (!components.sid)
                                                              return views;

                                                          const auto configs = components.sid->getSIDConfigs();
                                                          views.reserve(configs.size());

                                                          for (const auto& config : configs)
                                                          {
                                                              EmulatorUI::SIDConfigView view;

                                                              view.id = config.id;
                                                              view.baseAddress = config.baseAddress;
                                                              view.sid8580 = (config.model == SIDModel::MOS8580);
                                                              view.enabled = config.enabled;
                                                              view.volume = config.volume;
                                                              view.panning = config.panning;
                                                              view.muted = config.muted;
                                                              views.push_back(view);
                                                          }

                                                          return views;
                                                          },
                                                          [host](uint8_t id, bool muted) -> bool
                                                          {
                                                              return host->setSIDMuted(id, muted);
                                                          },
                                                          [host](uint8_t id, uint8_t volume) -> bool
                                                          {
                                                              return host->setSIDVolume(id, volume);
                                                          },
                                                          [host](uint8_t id, int8_t panning) -> bool
                                                          {
                                                              return host->setSIDPanning(id, panning);
                                                          },
                                                          [host](uint8_t id, bool enabled) -> bool
                                                          {
                                                              return host->setSIDEnabled(id, enabled);
                                                          },
                                                          [host](uint8_t id, bool sid8580) -> bool
                                                          {
                                                              return host->setSIDModel(id, sid8580 ? SIDModel::MOS8580 : SIDModel::MOS6581);
                                                          },
                                                          [host](uint8_t id, uint16_t address) -> bool
                                                          {
                                                              return host->setSIDAddress(id, address);
                                                          },
                                                          [host](uint8_t id, uint16_t address, bool sid8580) -> bool
                                                          {
                                                              SIDManager::SIDConfig config;

                                                              config.id = id;
                                                              config.baseAddress = address;
                                                              config.model = sid8580 ? SIDModel::MOS8580 : SIDModel::MOS6581;
                                                              config.enabled = true;
                                                              config.volume = 100;
                                                              config.panning = 0;
                                                              config.muted = false;

                                                              return host->addSID(config);
                                                          },
                                                          [host](uint8_t id) -> bool
                                                          {
                                                              return host->removeSID(id);
                                                          },

                                                          [&components]() -> EmulatorUI::DebuggerViewState
                                                          {
                                                              EmulatorUI::DebuggerViewState view;

                                                              // CPU registers
                                                              if (components.cpu)
                                                              {
                                                                  auto& cpu = view.cpu;

                                                                  cpu.available = true;

                                                                  cpu.a = components.cpu->getA();
                                                                  cpu.x = components.cpu->getX();
                                                                  cpu.y = components.cpu->getY();
                                                                  cpu.sp = components.cpu->getSP();
                                                                  cpu.sr = components.cpu->getSR();
                                                                  cpu.pc = components.cpu->getPC();

                                                                  cpu.totalCycles = components.cpu->getTotalCycles();

                                                                  cpu.instructionBoundary = components.cpu->isAtInstructionBoundary();
                                                              }

                                                              // VIC-II registers
                                                              if (components.vic)
                                                              {
                                                                  auto& vic = view.vic;

                                                                  const auto registers = components.vic->getRegisterDebugSnapshot();
                                                                  const auto badline = components.vic->getBadlineDebugSnapshot();

                                                                  vic.available = true;

                                                                  // Raster timing
                                                                  vic.rasterLine = registers.currentRaster;
                                                                  vic.rasterCycle = registers.currentCycle;
                                                                  vic.rasterCompare = registers.rasterInterruptLine;
                                                                  vic.badLine = badline.badLine;

                                                                  // Display configuration
                                                                  vic.displayEnabled = (registers.control & 0x10) != 0;
                                                                  vic.bitmapMode = (registers.control & 0x20) != 0;
                                                                  vic.extendedColorMode = (registers.control & 0x40) != 0;
                                                                  vic.multicolorMode = (registers.control2 & 0x10) != 0;

                                                                  vic.xScroll = registers.control2 & 0x07;
                                                                  vic.yScroll = registers.control & 0x07;

                                                                  // Memory configuration
                                                                  vic.vicBank = registers.vicBankBase;
                                                                  vic.screenAddress = registers.screenBase;
                                                                  vic.characterAddress = registers.charBase;
                                                                  vic.bitmapAddress = registers.bitmapBase;

                                                                  // Colors
                                                                  vic.borderColor = registers.borderColor & 0x0F;
                                                                  vic.backgroundColor = registers.backgroundColor0 & 0x0F;

                                                                  // Interrupts
                                                                  vic.irqStatus = registers.interruptStatus;
                                                                  vic.irqMask = registers.interruptEnable;
                                                                  vic.irqAsserted = registers.irqLineActive;

                                                                  // Bus arbitration
                                                                  vic.ba = components.vic->getBA();
                                                                  vic.aec = components.vic->getAEC();

                                                                  // Raw register values
                                                                  for (size_t i = 0; i < vic.registers.size(); ++i)
                                                                  {
                                                                          vic.registers[i] = components.vic->peekRegister(
                                                                              static_cast<uint16_t>(0xD000 + i));
                                                                  }
                                                                }

                                                                // SID registers
                                                                 if (components.sid)
                                                                 {
                                                                     const auto configs = components.sid->getSIDConfigs();

                                                                     view.sids.reserve(configs.size());

                                                                     for (const auto& config : configs)
                                                                     {
                                                                         const auto* chip = components.sid->getSID(config.id);

                                                                         if (!chip)
                                                                             continue;

                                                                         EmulatorUI::SIDRegisterView sid;

                                                                         sid.id = config.id;
                                                                         sid.baseAddress = config.baseAddress;
                                                                         sid.sid8580 = (config.model == SIDModel::MOS8580);
                                                                         sid.enabled = config.enabled;
                                                                         sid.muted = config.muted;
                                                                         sid.volume = config.volume;
                                                                         sid.panning = config.panning;
                                                                         sid.registers = chip->getRegisterDebugSnapshot();

                                                                         view.sids.push_back(sid);
                                                                       }

                                                                     }
                                                                     // Shared CIA snapshot helper
                                                                     const auto captureCIA =
                                                                        [](CIA6526* chip, uint8_t id, uint16_t baseAddress)
                                                                            -> EmulatorUI::CIARegisterView
                                                                     {
                                                                         EmulatorUI::CIARegisterView cia;

                                                                         if (!chip)
                                                                             return cia;

                                                                         const auto snapshot = chip->getRegisterDebugSnapshot();

                                                                         cia.available = true;

                                                                         cia.id = id;
                                                                         cia.baseAddress = baseAddress;
                                                                         cia.registers = snapshot.registers;
                                                                         cia.timerALatch = snapshot.timerALatch;
                                                                         cia.timerBLatch = snapshot.timerBLatch;
                                                                         cia.irqMask = snapshot.irqMask;
                                                                         cia.irqStatus = snapshot.irqStatus;
                                                                         cia.irqAsserted = snapshot.irqAsserted;
                                                                         cia.todClock = snapshot.todClock;
                                                                         cia.todAlarm = snapshot.todAlarm;
                                                                         cia.todStopped = snapshot.todStopped;
                                                                         cia.todLatched = snapshot.todLatched;
                                                                         cia.todAlarmSetMode = snapshot.todAlarmSetMode;
                                                                         cia.cntLevel = snapshot.cntLevel;
                                                                         cia.spLevel = snapshot.spLevel;
                                                                         cia.shiftRegister = snapshot.shiftRegister;
                                                                         cia.shiftCount = snapshot.shiftCount;

                                                                         return cia;
                                                                     };

                                                                     // CIA 1 and CIA 2
                                                                     view.cia1 = captureCIA(components.cia1.get(), 1, 0xDC00);
                                                                     view.cia2 = captureCIA(components.cia2.get(), 2, 0xDD00);

                                                                     // REU registers
                                                                     if (components.reu)
                                                                     {
                                                                         auto& reu = view.reu;

                                                                         const auto snapshot = components.reu->getRegisterDebugSnapshot();

                                                                         reu.available = true;
                                                                         reu.enabled = snapshot.enabled;
                                                                         reu.model = snapshot.model;
                                                                         reu.ramSize = snapshot.ramSize;
                                                                         reu.registers = snapshot.registers;

                                                                         // Live registers
                                                                         reu.c64Address = snapshot.c64Address;
                                                                         reu.reuAddress = snapshot.reuAddress;
                                                                         reu.transferLength = snapshot.transferLength;
                                                                         reu.transferLengthBytes = snapshot.transferLengthBytes;

                                                                         // Shadow registers
                                                                         reu.shadowC64Address = snapshot.shadowC64Address;
                                                                         reu.shadowREUAddress = snapshot.shadowREUAddress;
                                                                         reu.shadowTransferLength = snapshot.shadowTransferLength;

                                                                         // DMA state
                                                                         reu.dmaInProgress = snapshot.dmaInProgress;
                                                                         reu.dmaRequested = snapshot.dmaRequested;
                                                                         reu.ownsDMABus = snapshot.ownsDMABus;

                                                                         reu.dmaPhase = snapshot.dmaPhase;
                                                                         reu.transferType = snapshot.transferType;
                                                                         reu.remaining = snapshot.remaining;

                                                                         reu.verifyFailed = snapshot.verifyFailed;
                                                                         reu.endOfBlock = snapshot.endOfBlock;
                                                                     }

                                                                     // PLA memory mapping
                                                                     if (components.pla)
                                                                     {
                                                                         auto& pla = view.pla;

                                                                         const auto snapshot = components.pla->getRegisterDebugSnapshot();

                                                                         pla.available = true;

                                                                         // Memory configuration
                                                                         pla.memoryControl = snapshot.memoryControl;
                                                                         pla.modeIndex = snapshot.modeIndex;

                                                                         // Memory banking signals
                                                                         pla.loram = snapshot.loram;
                                                                         pla.hiram = snapshot.hiram;
                                                                         pla.charen = snapshot.charen;

                                                                         // Cartridge signals
                                                                         pla.game = snapshot.game;
                                                                         pla.exrom = snapshot.exrom;

                                                                         pla.cartridgeAttached = snapshot.cartridgeAttached;
                                                                         pla.gameKillerOverride = snapshot.gameKillerOverride;

                                                                         // Memory mapping
                                                                         pla.banks = snapshot.banks;

                                                                         // 6510 CPU port registers
                                                                         if (components.cpu6510Port)
                                                                         {
                                                                             pla.cpuPortAvailable = true;

                                                                             pla.cpuDDR = components.cpu6510Port->readDDR();
                                                                             pla.cpuPort = components.cpu6510Port->readPort();
                                                                             pla.effectivePort = components.cpu6510Port->getEffectivePort();
                                                                         }
                                                                     }

                                                                     // CPU disassembly
                                                                     if (components.cpu && components.bus)
                                                                     {
                                                                         auto& disassembly = view.disassembly;

                                                                         disassembly.currentPC = components.cpu->getPC();

                                                                         uint16_t address = disassembly.currentPC;

                                                                         constexpr size_t instructionCount = 20;

                                                                         disassembly.lines.reserve(instructionCount);

                                                                         for (size_t i = 0; i < instructionCount; ++i)
                                                                         {
                                                                             // Avoid inspecting mapped I/O until all device
                                                                             // peek methods have been verified as non-destructive.
                                                                             if (components.pla)
                                                                             {
                                                                                 bool ioMapped = false;

                                                                                 // Conservatively check all three possible
                                                                                 // instruction bytes before reading memory.
                                                                                 for (uint16_t offset = 0; offset < 3; ++offset)
                                                                                 {
                                                                                     const auto access =
                                                                                         components.pla->peekMemoryAccess(
                                                                                             static_cast<uint16_t>(address + offset));

                                                                                     if (access.bank == PLA::IO)
                                                                                     {
                                                                                         ioMapped = true;
                                                                                         break;
                                                                                     }
                                                                                 }

                                                                                 if (ioMapped)
                                                                                     break;
                                                                             }

                                                                             const uint8_t opcode = components.bus->peek(address);
                                                                             const auto& info = OPCODES[opcode];

                                                                             EmulatorUI::DisassemblyLineView line;

                                                                             line.address = address;
                                                                             line.opcode = opcode;
                                                                             line.length = info.length;

                                                                             line.currentInstruction =
                                                                                 components.cpu->isAtInstructionBoundary() &&
                                                                                 address == disassembly.currentPC;

                                                                             line.text = Disassembler::disassembleAt(address, *components.bus);

                                                                             disassembly.lines.push_back(line);

                                                                             // Advance to the next instruction
                                                                             const uint16_t nextAddress = static_cast<uint16_t>(
                                                                                     address + (info.length > 0 ? info.length : 1));

                                                                             if (nextAddress <= address)
                                                                                 break;

                                                                             address = nextAddress;
                                                                         }

                                                                         disassembly.available = !disassembly.lines.empty();
                                                                     }

                                                                     return view;
                                                                     },
                                                                     [host](ROMType type, const std::string& path)
                                                                     {
                                                                         host->setROMManagerPath(type, path);
                                                                     });

    components.stateMgr = std::make_unique<StateManager>(components, runtime);
}
