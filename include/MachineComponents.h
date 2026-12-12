// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MACHINE_COMPONENTS_H
#define MACHINE_COMPONENTS_H

#include <array>
#include <memory>
#include "AudioOutput.h"
#include "Bus.h"
#include "Cartridge.h"
#include "Cassette.h"
#include "CIA1.h"
#include "CIA2.h"
#include "CPU.h"
#include "CPU6510Port.h"
#include "DataBusLatch.h"
#include "EmulatorUI.h"
#include "ExpansionManager.h"
#include "Common/ExecutionHistory.h"
#include "IEC/IECBus.h"
#include "IEEE488/IEEE488Bus.h"
#include "Input/InputManager.h"
#include "Input/InputRouter.h"
#include "IRQLine.h"
#include "Input/Keyboard.h"
#include "MediaManager.h"
#include "Memory.h"
#include "NMILine.h"
#include "PLA.h"
#include "Printer/Printer.h"
#include "REU.h"
#include "SDLContext.h"
#include "Serial/RS232Device.h"
#include "Serial/VirtualModem.h"
#include "SID/SIDController.h"
#include "SID/SIDManager.h"
#include "Expansion/SwiftLink.h"
#include "Expansion/Turbo232.h"
#include "UserPort/UserPort.h"
#include "UserPort/UserPortRS232Adapter.h"
#include "Vic.h"
#include "VideoOutput.h"

class DebugManager;
class Drive;
class ResetController;
class StateManager;
class UIBridge;

struct MachineComponents
{
    std::unique_ptr<SDLContext> sdlContext;
    std::unique_ptr<VideoOutput> videoOutput;
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Cartridge> cart;
    std::unique_ptr<Cassette> cass;
    std::unique_ptr<CIA1> cia1;
    std::unique_ptr<CIA2> cia2;
    std::unique_ptr<CPU> cpu;
    std::unique_ptr<CPU6510Port> cpu6510Port;
    std::unique_ptr<DataBusLatch> dataBus;
    std::unique_ptr<DebugManager> debug;
    std::array<std::unique_ptr<Drive>, 16> drives;
    std::unique_ptr<EmulatorUI> ui;
    std::unique_ptr<ExecutionHistory> executionHistory;
    std::unique_ptr<ExpansionManager> expansionManager;
    std::unique_ptr<IECBus> iecBus;
    std::unique_ptr<Printer> printer;
    std::unique_ptr<IEEE488Bus> ieee488Bus;
    std::unique_ptr<InputManager> inputMgr;
    std::unique_ptr<InputRouter> inputRouter;
    std::unique_ptr<IRQLine> irq;
    std::unique_ptr<Keyboard> keyb;
    std::unique_ptr<MediaManager> media;
    std::unique_ptr<Memory> mem;
    std::unique_ptr<NMILine> nmiLine;
    std::unique_ptr<PLA> pla;
    std::unique_ptr<ResetController> resetCtl;
    std::unique_ptr<REU> reu;
    std::unique_ptr<RS232Device> rs232Device;
    std::unique_ptr<SIDManager> sid;
    std::unique_ptr<AudioOutput> audioOutput;
    std::unique_ptr<SIDController> sidController;
    std::unique_ptr<StateManager> stateMgr;
    std::unique_ptr<SwiftLink> swiftLink;
    std::unique_ptr<Turbo232> turbo232;
    std::unique_ptr<UIBridge> uiBridge;
    std::unique_ptr<UserPort> userPort;
    std::unique_ptr<UserPortRS232Adapter> userPortRS232Adapter;
    std::unique_ptr<Vic> vic;
    std::unique_ptr<VirtualModem> virtualModem;
    std::unique_ptr<VirtualModem> swiftLinkVirtualModem;
    std::unique_ptr<VirtualModem> turbo232VirtualModem;
};

#endif // MACHINE_COMPONENTS_H
