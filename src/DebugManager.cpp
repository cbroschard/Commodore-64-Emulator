// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "DebugManager.h"

#include <cstdio>

#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"
#include "Debug/TraceManager.h"
#include "MonitorController.h"

#include "Bus.h"
#include "Cartridge.h"
#include "Cassette.h"
#include "CIA1.h"
#include "CIA2.h"
#include "CPU.h"
#include "CPUBus.h"
#include "IEC/IECBus.h"
#include "IEEE488/IEEE488Bus.h"
#include "Input/InputManager.h"
#include "IRQLine.h"
#include "Input/Keyboard.h"
#include "PLA.h"
#include "REU.h"
#include "SID/SIDController.h"
#include "SID/SIDManager.h"
#include "Vic.h"
#include "Computer.h"

DebugManager::DebugManager(std::atomic<bool>& uiPausedRef)
    : uiPaused_(uiPausedRef),
      monitor_(std::make_unique<MLMonitor>()),
      backend_(std::make_unique<MLMonitorBackend>()),
      trace_(std::make_unique<TraceManager>()),
      monitorCtl_(std::make_unique<MonitorController>(uiPausedRef)),
      backendWired_(false),
      traceWired_(false)
{
    // Monitor window controller needs the monitor
    monitorCtl_->attachMonitorInstance(monitor_.get());

    // Monitor needs its backend (and trace manager for the "trace" command)
    monitor_->attachMLMonitorBackendInstance(backend_.get());
    monitor_->attachTraceManagerInstance(trace_.get());
}

DebugManager::~DebugManager() = default;

void DebugManager::openMonitor()
{
    if (monitorCtl_)
        monitorCtl_->open();
}

void DebugManager::toggleMonitor()
{
    if (monitorCtl_)
        monitorCtl_->toggle();
}

void DebugManager::closeMonitor()
{
    if (monitorCtl_)
        monitorCtl_->close();
}

void DebugManager::stepInstruction()
{
    if (backend_)
        backend_->cpuStepInstruction();
}

void DebugManager::wireBackend(Bus* c64Bus,
                              Computer* host,
                              Cartridge* cart,
                              Cassette* cass,
                              CIA1* cia1,
                              CIA2* cia2,
                              CPU* cpu,
                              CPUBus* bus,
                              DataBusLatch* dataBus,
                              ExecutionHistory* executionHistory,
                              IECBus* iecBus,
                              IEEE488Bus* ieee488Bus,
                              InputManager* inputMgr,
                              IRQLine* irq,
                              Keyboard* keyb,
                              PLA* pla,
                              REU* reu,
                              SIDController* sidController,
                              SIDManager* sid,
                              UserPort* userPort,
                              Vic* vic)
{
    if (backendWired_) return;
    backendWired_ = true;

    backend_->attachCPUBusInstance(bus);
    backend_->attachBusInstance(c64Bus);
    backend_->attachCartridgeInstance(cart);
    backend_->attachCassetteInstance(cass);
    backend_->attachCIA1Instance(cia1);
    backend_->attachCIA2Instance(cia2);
    backend_->attachComputerInstance(host);
    backend_->attachCPUInstance(cpu);
    backend_->attachDataBusLatchInstance(dataBus);
    backend_->attachExecutionHistoryInstance(executionHistory);
    backend_->attachIECBusInstance(iecBus);
    backend_->attachIEEE488BusInstance(ieee488Bus);
    backend_->attachInputManagerInstance(inputMgr);
    backend_->attachIRQLineInstance(irq);
    backend_->attachKeyboardInstance(keyb);
    backend_->attachPLAInstance(pla);
    backend_->attachREUInstance(reu);
    backend_->attachSIDControllerInstance(sidController);
    backend_->attachSIDInstance(sid);
    backend_->attachUserPortInstance(userPort);
    backend_->attachVICInstance(vic);
}

void DebugManager::wireTrace(CPU* cpu)
{
    if (traceWired_) return;
    traceWired_ = true;

    trace_->attachCPUInstance(cpu);
}

bool DebugManager::hasBreakpoint(uint16_t pc) const
{
    return monitor_ && monitor_->hasBreakpoint(pc);
}

bool DebugManager::onBreakpoint(uint16_t pc)
{
    if (!hasBreakpoint(pc))
        return false;

    char msg[64];
    std::snprintf(msg, sizeof(msg), ">>> Breakpoint hit at $%04X", pc);

    // Queue first, then open so the message is available to the monitor.
    monitor_->queueAsyncLine(msg);

    openMonitor();

    return true;
}

bool DebugManager::onWatchpoint()
{
    openMonitor();
    return true;
}

void DebugManager::tick()
{
    if (monitorCtl_)
        monitorCtl_->tick();
}

bool DebugManager::handleEvent(const SDL_Event& ev)
{
    return monitorCtl_ ? monitorCtl_->handleEvent(ev) : false;
}

MLMonitor& DebugManager::monitor()
{
    return *monitor_;
}

MLMonitorBackend& DebugManager::backend()
{
    return *backend_;
}

TraceManager& DebugManager::trace()
{
    return *trace_;
}

MonitorController& DebugManager::monitorController()
{
    return *monitorCtl_;
}
