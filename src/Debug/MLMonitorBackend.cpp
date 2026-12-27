// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <vector>
#include "6502/Disassembler.h"
#include "Chip/MOS6530.h"
#include "Chip/MOS6532.h"
#include "Drive/FDC177x.h"
#include "IEC/IECBus.h"
#include "IEC/IECDevice.h"
#include "IEC/IECDriveDiagnostics.h"
#include "Input/InputManager.h"
#include "Debug/MLMonitorBackend.h"
#include "Peripheral.h"
#include "Printer/Printer.h"
#include "Printer/MPS803.h"
#include "SID/SID.h"
#include "SID/SIDController.h"

static const char* cpuBusCycleTypeName(CPU::CpuBusCycleType type)
{
    switch (type)
    {
        case CPU::CpuBusCycleType::None:        return "None";
        case CPU::CpuBusCycleType::OpcodeFetch: return "OpcodeFetch";
        case CPU::CpuBusCycleType::Read:        return "Read";
        case CPU::CpuBusCycleType::Write:       return "Write";
        case CPU::CpuBusCycleType::DummyRead:   return "DummyRead";
        case CPU::CpuBusCycleType::DummyWrite:  return "DummyWrite";
        case CPU::CpuBusCycleType::StackRead:   return "StackRead";
        case CPU::CpuBusCycleType::StackWrite:  return "StackWrite";
        default:                                return "Unknown";
    }
}

static const char* c64ColorName(uint8_t c)
{
    static const char* names[16] =
    {
        "Black", "White", "Red", "Cyan",
        "Purple", "Green", "Blue", "Yellow",
        "Orange", "Brown", "Light Red", "Dark Grey",
        "Grey", "Light Green", "Light Blue", "Light Grey"
    };

    return names[c & 0x0F];
}

static int bit(bool v)
{
    return v ? 1 : 0;
}

static void appendVIATimerDebug(std::ostream& out, const DriveVIABase::VIATimerDebugView& t)
{
    out << "\n";
    out << "Timer Runtime State\n";
    out << "-------------------\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "T1 Counter: $"
        << std::setw(4) << static_cast<int>(t.timer1Counter)
        << "  Latch: $"
        << std::setw(4) << static_cast<int>(t.timer1Latch)
        << std::dec << std::setfill(' ')
        << "  Running: " << (t.timer1Running ? 1 : 0)
        << "  JustLoaded: " << (t.timer1JustLoaded ? 1 : 0)
        << "  ReloadPending: " << (t.timer1ReloadPending ? 1 : 0)
        << "  InhibitIRQ: " << (t.timer1InhibitIRQ ? 1 : 0)
        << "  PB7: " << (t.timer1PB7Level ? 1 : 0)
        << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "T2 Counter: $"
        << std::setw(4) << static_cast<int>(t.timer2Counter)
        << "  Latch: $"
        << std::setw(4) << static_cast<int>(t.timer2Latch)
        << std::dec << std::setfill(' ')
        << "  Running: " << (t.timer2Running ? 1 : 0)
        << "  JustLoaded: " << (t.timer2JustLoaded ? 1 : 0)
        << "  InhibitIRQ: " << (t.timer2InhibitIRQ ? 1 : 0)
        << "  LowLatchByte: $"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(t.timer2LowLatchByte)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";
}

static std::string cycleSlotMarkers(const Vic::VicCycleSlot& slot)
{
    std::string flags;

    auto add = [&](const char* name)
    {
        if (!flags.empty())
            flags += " ";
        flags += name;
    };

    if (slot.rasterIrqSample)
        add("IRQ");

    if (slot.latchRasterState)
        add("LATCH");

    if (slot.sampleBadline)
        add("BADSMPL");

    if (slot.startSpriteDmaCheck)
        add("SPRDMA");

    if (slot.transferDisplayState)
        add("DISPXFER");

    if (slot.startBadlineFetch)
        add("DMASTART");

    if (slot.refresh)
        add("REFRESH");

    return flags.empty() ? "-" : flags;
}

static void dumpDriveCIARegisters(const DriveCIABase* cia, const std::string& name)
{
    if (!cia)
    {
        std::cout << name << " is unavailable.\n";
        return;
    }

    const auto registers = cia->getRegsView();

    std::stringstream oss;

    oss << name << " Registers:\n";
    oss << std::left;

    // Ports
    oss << "  PORTA:  " << std::setw(10) << "" << "$" << hex2(registers.portA)
        << std::setw(6) << "" << "PORTB:  " << std::setw(10) << ""
        << "$" << hex2(registers.portB) << "\n";

    oss << "  DDRA:   " << std::setw(10) << "" << "$" << hex2(registers.ddrA)
        << std::setw(4) << ""
        << "  DDRB:   " << std::setw(10) << "" << "$" << hex2(registers.ddrB) << "\n";

    // Timer bytes
    oss << "  TimerA Low Byte:  $" << hex2(registers.tAL)
        << std::setw(6) << ""
        << "TimerA High Byte: $" << hex2(registers.tAH) << "\n";

    oss << "  TimerB Low Byte:  $" << hex2(registers.tBL)
        << std::setw(6) << ""
        << "TimerB High Byte: $" << hex2(registers.tBH) << "\n";

    // Timer words
    oss << "  TimerA Counter:   $" << hex4(registers.tA)
        << std::setw(4) << "" << "TimerA Latch:  "
        << std::setw(3) << "" << "$" << hex4(registers.taLAT) << "\n";

    oss << "  TimerB Counter:   $" << hex4(registers.tB)
        << std::setw(4) << "" << "TimerB Latch:  "
        << std::setw(3) << "" << "$" << hex4(registers.tbLAT) << "\n";

    // Time-of-day registers
    oss << "  TOD 10ths:        $" << hex2(registers.tod10)
        << std::setw(6) << ""
        << "TOD Seconds:      $" << hex2(registers.todSec) << "\n";

    oss << "  TOD Minutes:      $" << hex2(registers.todMin)
        << std::setw(6) << ""
        << "TOD Hours:        $" << hex2(registers.todHour) << "\n";

    // Serial and interrupt registers
    oss << "  Serial Data:      $" << hex2(registers.sd)
        << std::setw(6) << ""
        << "IER:              $" << hex2(registers.ier) << "\n";

    oss << "  CRA:              $" << hex2(registers.cra)
        << std::setw(6) << ""
        << "CRB:              $" << hex2(registers.crb) << "\n";

    oss << "  IFR:              $" << hex2(registers.interruptStatus)
        << std::setw(6) << ""
        << "IER:              $" << hex2(registers.ier) << "\n";

    // IEC diagnostics
    const auto iec = cia->getIECDecodeView();

    if (iec.available)
    {
        oss << "\n";
        oss << "CIA IEC Decode (" << iec.modelName << "):\n";

        oss << "  PR:              $" << hex2(iec.pr)
            << std::setw(6) << ""
            << "DDR:             $" << hex2(iec.ddr) << "\n";

        oss << "  Raw pins:        "
            << "PA=$" << hex2(iec.rawPortAPins)
            << "  PB=$" << hex2(iec.rawPortBPins)
            << "\n";

        oss << "  Cached inputs:   "
            << "ATN="  << (iec.atnInLow  ? "L" : "H")
            << "  CLK=" << (iec.clkInLow  ? "L" : "H")
            << "  DATA=" << (iec.dataInLow ? "L" : "H")
            << "  SRQ=" << (iec.srqInLow  ? "L" : "H")
            << "\n";

        oss << "  Output decode:   "
            << "busDirOutput=" << iec.busDirOutput
            << "  atnAckDataLow=" << iec.atnAckDataLow
            << "  datOutLow=" << iec.datOutAssertLow
            << "  clkOutLow=" << iec.clkOutAssertLow
            << "\n";

        oss << "  Resolved pins:   "
            << "ATN="  << (iec.resolvedAtnLow  ? "L" : "H")
            << "  CLK=" << (iec.resolvedClkLow  ? "L" : "H")
            << "  DATA=" << (iec.resolvedDataLow ? "L" : "H")
            << "\n";

        oss << "  Final outputs:   "
            << "DATA_low=" << iec.finalDataLow
            << "  CLK_low=" << iec.finalClkLow
            << "\n";
    }

    // Recent IEC writes
    oss << "\n  Last IEC writes:\n";

    for (const auto& w : iec.writeHistory)
    {
        if (!w.valid)
            continue;

        oss << "    PC=$" << hex4(w.pc)
            << " return=$" << hex4(w.retTarget)
            << " $" << hex4(w.address)
            << " reg=" << int(w.reg)
            << " value=$" << hex2(w.value)
            << " -> PR=$" << hex2(w.prAfter)
            << " DDR=$" << hex2(w.ddrAfter)
            << "\n";
    }

    // Recent IEC reads
    oss << "\n  Last IEC reads:\n";

    for (const auto& r : iec.readHistory)
    {
        if (!r.valid)
            continue;

        oss << "    PC=$" << hex4(r.pc)
            << " return=$" << hex4(r.retTarget)
            << " $" << hex4(r.address)
            << " reg=" << int(r.reg)
            << " value=$" << hex2(r.value);

        if (r.timingAvailable)
        {
            oss << " cycle=" << r.cycle
                << " PRB=$" << hex2(r.portB)
                << " DDR=$" << hex2(r.ddrB)
                << " PINS=$" << hex2(r.rawPins)
                << " ATN=" << (r.atnLow ? "L" : "H")
                << " CLK=" << (r.clkLow ? "L" : "H")
                << " DATA=" << (r.dataLow ? "L" : "H")
                << " SRQ=" << (r.srqLow ? "L" : "H");
        }

        oss << "\n";
    }

    // Repeated-read diagnostics
    oss << "\n  Repeated read:   value=$"
        << hex2(iec.lastReadValue)
        << " sameCount=" << iec.sameReadCount
        << "\n";

    std::cout << oss.str();
}

static void dumpDriveFDCRegisters(const DriveFDCBase* fdc, const std::string& name)
{
    if (!fdc)
    {
        std::cout << name << " is unavailable.\n";
        return;
    }

    const auto registers = fdc->getRegsView();

    auto yn = [](bool value)
    {
        return value ? "Y" : "N";
    };

    auto st = [&](uint8_t mask)
    {
        return (registers.status & mask) != 0;
    };

    auto decodeCmd = [](uint8_t cmd) -> const char*
    {
        switch (cmd & 0xF0)
        {
            case 0x00: return "RESTORE (I)";
            case 0x10: return "SEEK (I)";
            case 0x20: return "STEP (I)";
            case 0x40: return "STEP IN (I)";
            case 0x60: return "STEP OUT (I)";
            case 0x80: return "READ SECTOR (II)";
            case 0xA0: return "WRITE SECTOR (II)";
            case 0xC0: return "READ ADDRESS (III)";
            case 0xD0: return "FORCE INT (IV)";
            case 0xE0: return "READ TRACK (III)";
            case 0xF0: return "WRITE TRACK (III)";
            default:   return "UNKNOWN";
        }
    };

    auto hexByte = [](uint32_t value)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex
          << std::setw(2) << std::setfill('0')
          << (value & 0xFF);

        return s.str();
    };

    auto hexWord = [](uint32_t value)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex
          << std::setw(4) << std::setfill('0')
          << (value & 0xFFFF);

        return s.str();
    };

    std::ostringstream oss;

    oss << name << " Registers:\n";

    oss << "  Status:  $" << hexByte(registers.status)
        << "  [BUSY=" << yn(st(0x01))
        << " DRQ=" << yn(st(0x02))
        << " LOST/T0=" << yn(st(0x04))
        << " CRC=" << yn(st(0x08))
        << " RNF=" << yn(st(0x10))
        << " SPIN/DD=" << yn(st(0x20))
        << " WP=" << yn(st(0x40))
        << " MOTOR=" << yn(st(0x80))
        << "]\n";

    oss << "  Command: $" << hexByte(registers.command)
        << "  " << decodeCmd(registers.command) << "\n";

    oss << "  Track:   $" << hexByte(registers.track)
        << " (" << std::dec
        << static_cast<unsigned>(registers.track) << ")\n";

    oss << "  Sector:  $" << hexByte(registers.sector)
        << " (" << std::dec
        << static_cast<unsigned>(registers.sector) << ")\n";

    oss << "  Data:    $" << hexByte(registers.data)
        << " (" << std::dec
        << static_cast<unsigned>(registers.data) << ")\n";

    oss << "  DRQ:     " << yn(registers.drq)
        << "  (check=" << yn(fdc->checkDRQActive()) << ")\n";

    oss << "  INTRQ:   " << yn(registers.intrq)
        << "  (check=" << yn(fdc->checkIRQActive()) << ")\n";

    oss << "  Sector Size: $"
        << hexWord(registers.currentSectorSize)
        << " (" << std::dec
        << registers.currentSectorSize << " bytes)\n";

    oss << "  Data Index:  $"
        << hexByte(registers.dataIndex)
        << " (" << std::dec
        << static_cast<unsigned>(registers.dataIndex)
        << ")\n";

    oss << "  In-Progress: read="
        << yn(registers.readSectorInProgress)
        << " write=" << yn(registers.writeSectorInProgress)
        << " cyclesUntilEvent="
        << registers.cyclesUntilEvent << "\n";

    std::cout << oss.str();
}

static void dumpDriveMechanism(const DriveMechanismDebugView& m, const std::string& name)
{
    std::ostringstream out;

    auto yesNo = [](bool value)
    {
        return value ? "YES" : "NO";
    };

    auto hex8 = [](uint8_t value)
    {
        std::ostringstream s;

        s << "$"
          << std::uppercase
          << std::hex
          << std::setfill('0')
          << std::setw(2)
          << static_cast<unsigned>(value);

        return s.str();
    };

    out << name << ":\n";

    // -----------------------------------------
    // Media
    // -----------------------------------------
    out << "\nMedia\n";
    out << "-------------------\n";

    out << "Disk Inserted:   " << yesNo(m.diskInserted) << "\n";

    if (m.diskInserted)
    {
        out << "Disk Path:       "
            << (m.diskPath.empty() ? "(unknown)" : m.diskPath)
            << "\n";
    }

    if (m.hasWriteProtect)
    {
        out << "Write Protected: "
            << yesNo(m.writeProtected) << "\n";
    }

    // -----------------------------------------
    // Motor / Head
    // -----------------------------------------
    out << "\nMotor / Head\n";
    out << "-------------------\n";

    out << "Motor:           " << (m.motorOn ? "ON" : "OFF") << "\n";

    out << "Track:           "
        << static_cast<unsigned>(m.track) << "\n";

    out << "Sector:          "
        << static_cast<unsigned>(m.sector) << "\n";

    if (m.hasHalfTrack)
    {
        out << "Half Track:      "
            << static_cast<unsigned>(m.halfTrack) << "\n";
    }

    if (m.hasSide)
    {
        out << "Side:            "
            << static_cast<unsigned>(m.side) << "\n";
    }

    if (m.hasStepperPhase)
    {
        out << "Stepper Phase:   "
            << static_cast<unsigned>(m.stepperPhase) << "\n";
    }

    // -----------------------------------------
    // GCR
    // -----------------------------------------
    if (m.hasGCR)
    {
        out << "\nGCR\n";
        out << "-------------------\n";

        out << "Track Loaded:    "
            << static_cast<unsigned>(m.loadedGCRTrack) << "\n";

        out << "Stream Valid:    "
            << yesNo(m.gcrValid) << "\n";

        out << "Position:        "
            << m.gcrPosition << "\n";
    }

    // -----------------------------------------
    // Disk signals
    // -----------------------------------------
    if (m.hasDiskSignals)
    {
        out << "\nDisk Signals\n";
        out << "-------------------\n";

        out << "SYNC:            "
            << yesNo(m.syncDetected) << "\n";

        out << "Byte Ready:      "
            << yesNo(m.byteReady) << "\n";
    }

    // -----------------------------------------
    // Data latches
    // -----------------------------------------
    if (m.hasDataLatches)
    {
        out << "\nData Latches\n";
        out << "-------------------\n";

        out << "Read Latch:      "
            << hex8(m.readLatch) << "\n";

        out << "Write Latch:     "
            << hex8(m.writeLatch) << "\n";
    }

    // -----------------------------------------
    // Modified track information
    // -----------------------------------------
    if (m.hasDirtyState)
    {
        out << "\nModified Tracks\n";
        out << "-------------------\n";

        out << "Pending Changes: "
            << yesNo(m.gcrDirty) << "\n";

        out << "Bytes Written:   "
            << m.gcrBytesWritten << "\n";
    }

    std::cout << out.str();
}

static void dumpDriveRIOTRegisters(const MOS6532* riot, const std::string& name)
{
    if (!riot)
    {
        std::cout << name << " is unavailable.\n";
        return;
    }

    const auto r = riot->getDebugView();

    std::ostringstream out;

    out << name << " Registers:\n";

    out << std::uppercase
        << std::hex
        << std::setfill('0');

    auto hex8 = [](uint8_t value)
    {
        std::ostringstream s;
        s << "$"
          << std::uppercase
          << std::hex
          << std::setfill('0')
          << std::setw(2)
          << static_cast<unsigned>(value);
        return s.str();
    };

    auto hex16 = [](uint16_t value)
    {
        std::ostringstream s;
        s << "$"
          << std::uppercase
          << std::hex
          << std::setfill('0')
          << std::setw(4)
          << static_cast<unsigned>(value);
        return s.str();
    };

    auto yesNo = [](bool value)
    {
        return value ? "YES" : "NO";
    };

    out << "\nPorts\n";
    out << "-------------------\n";

    out << "Port A Output: " << hex8(r.portA)
        << "  Input: " << hex8(r.portAInput)
        << "  DDRA: " << hex8(r.ddrA) << "\n";

    out << "Port B Output: " << hex8(r.portB)
        << "  Input: " << hex8(r.portBInput)
        << "  DDRB: " << hex8(r.ddrB) << "\n";

    out << "\nTimer\n";
    out << "-------------------\n";

    out << "Counter:       " << hex8(r.timer) << "\n";
    out << "Prescaler:     " << hex16(r.timerPrescaler) << "\n";
    out << "Divider:       " << hex16(r.timerDivider) << "\n";

    out << "Running:       " << yesNo(r.timerRunning) << "\n";
    out << "Underflowed:   " << yesNo(r.timerUnderflowed) << "\n";

    out << "\nInterrupts\n";
    out << "-------------------\n";

    out << "Flags:         " << hex8(r.interruptFlags) << "\n";
    out << "Timer IRQ En:  " << yesNo(r.timerIRQEnabled) << "\n";
    out << "PA7 IRQ En:    " << yesNo(r.pa7IRQEnabled) << "\n";
    out << "PA7 Edge:      "
        << (r.pa7PositiveEdge ? "POSITIVE" : "NEGATIVE") << "\n";
    out << "Previous PA7:  " << (r.previousPA7 ? 1 : 0) << "\n";
    out << "IRQ Active:    " << yesNo(r.irqActive) << "\n";

    std::cout << out.str();
}

static void dumpDriveRRIOTRegisters(const MOS6530* rriot, const std::string& name)
{
    if (!rriot)
    {
        std::cout << name << " is unavailable.\n";
        return;
    }

    const auto r = rriot->getDebugView();

    std::ostringstream out;

    auto hex8 = [](uint8_t value)
    {
        std::ostringstream s;
        s << "$"
          << std::uppercase
          << std::hex
          << std::setfill('0')
          << std::setw(2)
          << static_cast<unsigned>(value);
        return s.str();
    };

    auto hex16 = [](uint16_t value)
    {
        std::ostringstream s;
        s << "$"
          << std::uppercase
          << std::hex
          << std::setfill('0')
          << std::setw(4)
          << static_cast<unsigned>(value);
        return s.str();
    };

    auto yesNo = [](bool value)
    {
        return value ? "YES" : "NO";
    };

    out << name << " Registers:\n";

    out << "\nPorts\n";
    out << "-------------------\n";

    out << "Port A Output: " << hex8(r.portA)
        << "  Input: " << hex8(r.portAInput)
        << "  DDRA: " << hex8(r.ddrA) << "\n";

    out << "Port B Output: " << hex8(r.portB)
        << "  Input: " << hex8(r.portBInput)
        << "  DDRB: " << hex8(r.ddrB) << "\n";

    out << "\nTimer\n";
    out << "-------------------\n";

    out << "Counter:       " << hex8(r.timer) << "\n";
    out << "Prescaler:     " << hex16(r.timerPrescaler) << "\n";
    out << "Divider:       " << hex16(r.timerDivider) << "\n";

    out << "Running:       " << yesNo(r.timerRunning) << "\n";
    out << "Underflowed:   " << yesNo(r.timerUnderflowed) << "\n";

    out << "\nInterrupts\n";
    out << "-------------------\n";

    out << "Flags:         " << hex8(r.interruptFlags) << "\n";
    out << "Timer IRQ En:  " << yesNo(r.timerIRQEnabled) << "\n";
    out << "IRQ Active:    " << yesNo(r.irqActive) << "\n";

    std::cout << out.str();
}

static void dumpDriveVIARegisters(const DriveVIABase* via, const std::string& name)
{
    if (!via)
    {
        std::cout << name << " is not available.\n";
        return;
    }

    const auto registers = via->getRegsView();
    const auto mech = via->getMechanicsInfo();

    auto hexByte = [](uint32_t value)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex
          << std::setw(2) << std::setfill('0')
          << (value & 0xFF);
        return s.str();
    };

    auto hexWord = [](uint8_t hi, uint8_t lo)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex
          << std::setw(4) << std::setfill('0')
          << ((static_cast<uint16_t>(hi) << 8) | lo);
        return s.str();
    };

    std::ostringstream oss;

    oss << name << " Registers:\n";

    oss << "  ORB: $" << hexByte(registers.orbIRB)
        << "  ORA: $" << hexByte(registers.oraIRA) << "\n";

    oss << "  DDRB: $" << hexByte(registers.ddrB)
        << "  DDRA: $" << hexByte(registers.ddrA) << "\n";

    oss << "  T1 Low Byte:   $" << hexByte(registers.t1CL)
        << "  T1 High Byte:  $" << hexByte(registers.t1CH) << "\n";

    oss << "  T1 Latch Low:  $" << hexByte(registers.t1LL)
        << "  T1 Latch High: $" << hexByte(registers.t1LH) << "\n";

    oss << "  T2 Low Byte:   $" << hexByte(registers.t2CL)
        << "  T2 High Byte:  $" << hexByte(registers.t2CH) << "\n";

    oss << "  T1 Counter:    $"
        << hexWord(registers.t1CH, registers.t1CL)
        << "  T1 Latch: $"
        << hexWord(registers.t1LH, registers.t1LL)
        << "\n";

    oss << "  T2 Counter:    $"
        << hexWord(registers.t2CH, registers.t2CL)
        << "\n";

    oss << "  Serial Shift:  $" << hexByte(registers.sr) << "\n";
    oss << "  Aux Control:   $" << hexByte(registers.acr) << "\n";
    oss << "  Periph Ctrl:   $" << hexByte(registers.pcr) << "\n";
    oss << "  IFR:           $" << hexByte(registers.ifr) << "\n";
    oss << "  IER:           $" << hexByte(registers.ier) << "\n";
    oss << "  ORA(no HS):    $" << hexByte(registers.oraNoHS) << "\n";

    oss << "  IRQ Active:    "
        << (via->checkIRQActive() ? "YES" : "NO")
        << "\n";

    if (mech.valid)
    {
        oss << "\nMechanics (decoded):\n";

        oss << "  Motor:   "
            << (mech.motorOn ? "ON" : "OFF") << "\n";

        oss << "  LED:     "
            << (mech.ledOn ? "ON" : "OFF") << "\n";

        oss << "  Density: code="
            << static_cast<unsigned>(mech.densityCode)
            << " (0-3)\n";
    }

    appendVIATimerDebug(oss, via->getTimerDebugView());

    std::cout << oss.str();
}

static bool findDriveHardware(const Drive* drive, DriveHardwareType type, size_t index, DriveHardwareInfo& result)
{
    if (!drive)
        return false;

    size_t found = 0;

    for (const auto& hardware : drive->enumerateDriveHardware())
    {
        if (hardware.type != type)
            continue;

        if (found == index)
        {
            result = hardware;
            return true;
        }

        ++found;
    }

    return false;
}

const char* ownerName(Vic::BusOwner owner)
{
    switch (owner)
    {
        case Vic::BusOwner::CPU:           return "CPU";
        case Vic::BusOwner::Graphics:      return "Graphics";
        case Vic::BusOwner::Refresh:       return "Refresh";
        case Vic::BusOwner::BadLine:       return "BadLine";
        case Vic::BusOwner::SpritePointer: return "SpritePtr";
        case Vic::BusOwner::SpriteData:    return "SpriteData";
        case Vic::BusOwner::Idle:          return "Idle";
    }

    return "Unknown";
}

static const char* vicModeNameFromRegisters(uint8_t d011, uint8_t d016)
{
    const bool ecm = (d011 & 0x40) != 0;
    const bool bmm = (d011 & 0x20) != 0;
    const bool mcm = (d016 & 0x10) != 0;

    const uint8_t mode = (ecm ? 0x04 : 0x00) | (bmm ? 0x02 : 0x00) | (mcm ? 0x01 : 0x00);

    switch (mode)
    {
        case 0x00:
            return "Standard Text";

        case 0x01:
            return "Multicolor Text";

        case 0x02:
            return "Standard Bitmap";

        case 0x03:
            return "Multicolor Bitmap";

        case 0x04:
            return "Extended Color Text";

        case 0x05:
            return "Invalid Text Mode";

        case 0x06:
            return "Invalid Bitmap Mode";

        case 0x07:
            return "Invalid Multicolor Bitmap Mode";
    }

    return "Unknown";
}

static const Vic::RasterRowStateSnapshot* selectVicRowSnapshot(int raster, bool& usingPreviousFrame,
    const std::vector<Vic::RasterRowStateSnapshot>& currentRows,
    const std::vector<Vic::RasterRowStateSnapshot>& previousRows)
{
    usingPreviousFrame = false;

    if (raster >= 0 && raster < static_cast<int>(currentRows.size()) && currentRows[raster].valid)
        return &currentRows[raster];

    if (raster >= 0 && raster < static_cast<int>(previousRows.size()) && previousRows[raster].valid)
    {
        usingPreviousFrame = true;
        return &previousRows[raster];
    }

    return nullptr;
}

static std::string vicRasterRowStateDetailFromVectors(
    int raster,
    bool preferPreviousFrame,
    const std::vector<Vic::RasterRowStateSnapshot>& currentRows,
    const std::vector<Vic::RasterRowStateSnapshot>& previousRows,
    int maxRaster)
{
    std::ostringstream out;

    if (raster < 0 || raster >= maxRaster)
        return "";

    const auto& primary =
        preferPreviousFrame ? previousRows : currentRows;

    const auto& fallback =
        preferPreviousFrame ? currentRows : previousRows;

    const Vic::RasterRowStateSnapshot* s = nullptr;

    if (raster < static_cast<int>(primary.size()) && primary[raster].valid)
        s = &primary[raster];
    else if (raster < static_cast<int>(fallback.size()) && fallback[raster].valid)
        s = &fallback[raster];

    if (!s)
        return " rowstate unavailable";

    const int rel = s->firstBadlineY >= 0 ? (raster - s->firstBadlineY) : -1;
    const int displayRow = rel >= 0 ? (rel / 8) : -1;

    const int fineY = static_cast<int>(s->d011 & 0x07);
    const int rasterLow3 = raster & 0x07;
    const bool badlineByFineY = rasterLow3 == fineY;

    const int matrixRow = s->vcBase / 40;
    const int vmliRow = s->vmliBase / 40;

    out << " rowstate"
        << " firstBadlineY " << s->firstBadlineY
        << " fineY " << fineY
        << " rows " << (((s->d011 & 0x08) != 0) ? 25 : 24)
        << " rasterLow3 " << rasterLow3
        << " badlineByFineY " << (badlineByFineY ? 1 : 0)
        << " rc " << static_cast<int>(s->rc)
        << " vcBase " << s->vcBase
        << " matrixRow " << matrixRow
        << " vmliBase " << s->vmliBase
        << " vmliRow " << vmliRow
        << " vmliFetchIndex " << static_cast<int>(s->vmliFetchIndex)
        << " displayEnabled " << (s->displayEnabled ? 1 : 0)
        << " displayEnabledNext " << (s->displayEnabledNext ? 1 : 0)
        << " badLine " << (s->badLine ? 1 : 0)
        << " badLineSampled " << (s->badLineSampled ? 1 : 0)
        << " displayRowApprox " << displayRow;

    return out.str();
}

static const char* vicRasterEventKindName(Vic::RasterEventKind kind)
{
    switch (kind)
    {
        case Vic::RasterEventKind::Color:             return "Color";
        case Vic::RasterEventKind::Control:           return "Control $D011";
        case Vic::RasterEventKind::RasterIRQTarget:   return "Raster IRQ $D012";
        case Vic::RasterEventKind::Control2:          return "Control2 $D016";
        case Vic::RasterEventKind::MemoryPointer:     return "Memory ptr $D018";
        case Vic::RasterEventKind::SpritePriority:    return "Sprite priority";
        case Vic::RasterEventKind::SpriteMode:        return "Sprite mode";
        case Vic::RasterEventKind::SpriteXExpansion:  return "Sprite X expansion";
        case Vic::RasterEventKind::SpriteYExpansion:  return "Sprite Y expansion";
        case Vic::RasterEventKind::SpriteEnable:      return "Sprite enable";
        case Vic::RasterEventKind::SpriteX:           return "Sprite X position";
    }

    return "Unknown";
}

static uint16_t vicScreenBaseFromD018(uint8_t d018)
{
    return static_cast<uint16_t>((d018 & 0xF0) << 6);
}

static uint16_t vicCharBaseFromD018(uint8_t d018)
{
    return static_cast<uint16_t>(((d018 >> 1) & 0x07) * 0x0800);
}

static uint16_t vicBitmapBaseFromD018(uint8_t d018)
{
    return static_cast<uint16_t>(((d018 >> 3) & 0x01) * 0x2000);
}

static std::string vicRasterEventDetail(const Vic::RasterEventRecord& e)
{
    std::ostringstream out;

    switch (e.kind)
    {
        case Vic::RasterEventKind::Control:
        {
            const uint8_t oldVal = e.oldValue & 0x7F;
            const uint8_t newVal = e.newValue & 0x7F;

            out << "$D011"
                << " YSC " << int(oldVal & 0x07) << "->" << int(newVal & 0x07)
                << " RSEL " << ((oldVal & 0x08) ? 1 : 0) << "->" << ((newVal & 0x08) ? 1 : 0)
                << " DEN " << ((oldVal & 0x10) ? 1 : 0) << "->" << ((newVal & 0x10) ? 1 : 0)
                << " BMM " << ((oldVal & 0x20) ? 1 : 0) << "->" << ((newVal & 0x20) ? 1 : 0)
                << " ECM " << ((oldVal & 0x40) ? 1 : 0) << "->" << ((newVal & 0x40) ? 1 : 0);

            return out.str();
        }

        case Vic::RasterEventKind::RasterIRQTarget:
        {
            out << "$D012 raster IRQ target low byte $"
                << std::hex << std::uppercase
                << std::setw(2) << std::setfill('0')
                << static_cast<int>(e.oldValue)
                << "->$"
                << std::setw(2)
                << static_cast<int>(e.newValue)
                << std::dec << std::nouppercase << std::setfill(' ');

            return out.str();
        }

        case Vic::RasterEventKind::Control2:
        {
            const uint8_t oldVal = e.oldValue & 0x1F;
            const uint8_t newVal = e.newValue & 0x1F;

            out << "$D016"
                << " XSC " << int(oldVal & 0x07) << "->" << int(newVal & 0x07)
                << " CSEL " << ((oldVal & 0x08) ? 1 : 0) << "->" << ((newVal & 0x08) ? 1 : 0)
                << " MCM " << ((oldVal & 0x10) ? 1 : 0) << "->" << ((newVal & 0x10) ? 1 : 0);

            return out.str();
        }

        case Vic::RasterEventKind::MemoryPointer:
        {
            const uint8_t oldVal = e.oldValue & 0xFE;
            const uint8_t newVal = e.newValue & 0xFE;

            out << "$D018"
                << " screen $"
                << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
                << vicScreenBaseFromD018(oldVal)
                << "->$" << std::setw(4) << vicScreenBaseFromD018(newVal)
                << " char $" << std::setw(4) << vicCharBaseFromD018(oldVal)
                << "->$" << std::setw(4) << vicCharBaseFromD018(newVal)
                << " bitmap $" << std::setw(4) << vicBitmapBaseFromD018(oldVal)
                << "->$" << std::setw(4) << vicBitmapBaseFromD018(newVal)
                << std::dec << std::nouppercase << std::setfill(' ');

            return out.str();
        }

        case Vic::RasterEventKind::Color:
            out << "color register write";
            return out.str();

        case Vic::RasterEventKind::SpritePriority:
            out << "$D01B sprite priority";
            return out.str();

        case Vic::RasterEventKind::SpriteMode:
            out << "$D01C sprite multicolor";
            return out.str();

        case Vic::RasterEventKind::SpriteXExpansion:
            out << "$D01D sprite X expansion";
            return out.str();

        case Vic::RasterEventKind::SpriteYExpansion:
            out << "$D017 sprite Y expansion";
            return out.str();

        case Vic::RasterEventKind::SpriteEnable:
            out << "$D015 sprite enable";
            return out.str();

        case Vic::RasterEventKind::SpriteX:
            out << "sprite X register write";
            return out.str();
    }

    return "";
}

static const char* vicFetchKindName(Vic::FetchKind kind)
{
    switch (kind)
    {
        case Vic::FetchKind::None:        return "None";
        case Vic::FetchKind::Graphics:    return "Graphics";

        case Vic::FetchKind::SpritePtr0:  return "SpritePtr0";
        case Vic::FetchKind::SpritePtr1:  return "SpritePtr1";
        case Vic::FetchKind::SpritePtr2:  return "SpritePtr2";
        case Vic::FetchKind::SpritePtr3:  return "SpritePtr3";
        case Vic::FetchKind::SpritePtr4:  return "SpritePtr4";
        case Vic::FetchKind::SpritePtr5:  return "SpritePtr5";
        case Vic::FetchKind::SpritePtr6:  return "SpritePtr6";
        case Vic::FetchKind::SpritePtr7:  return "SpritePtr7";

        case Vic::FetchKind::SpriteData0: return "SpriteData0";
        case Vic::FetchKind::SpriteData1: return "SpriteData1";
        case Vic::FetchKind::SpriteData2: return "SpriteData2";
        case Vic::FetchKind::SpriteData3: return "SpriteData3";
        case Vic::FetchKind::SpriteData4: return "SpriteData4";
        case Vic::FetchKind::SpriteData5: return "SpriteData5";
        case Vic::FetchKind::SpriteData6: return "SpriteData6";
        case Vic::FetchKind::SpriteData7: return "SpriteData7";
    }

    return "Unknown";
}

const char* vicBusOwnerName(Vic::BusOwner owner)
{
    switch (owner)
    {
        case Vic::BusOwner::CPU:           return "CPU";
        case Vic::BusOwner::Graphics:      return "Graphics";
        case Vic::BusOwner::Refresh:       return "Refresh";
        case Vic::BusOwner::BadLine:       return "BadLine";
        case Vic::BusOwner::SpritePointer: return "SpritePointer";
        case Vic::BusOwner::SpriteData:    return "SpriteData";
        case Vic::BusOwner::Idle:          return "Idle";
    }

    return "Unknown";
}

static bool vicFetchKindIsSpritePointer(Vic::FetchKind kind)
{
    return kind >= Vic::FetchKind::SpritePtr0 &&
           kind <= Vic::FetchKind::SpritePtr7;
}

static bool vicFetchKindIsSpriteData(Vic::FetchKind kind)
{
    return kind >= Vic::FetchKind::SpriteData0 &&
           kind <= Vic::FetchKind::SpriteData7;
}

MLMonitorBackend::MLMonitorBackend() :
    bus(nullptr),
    c64Bus(nullptr),
    cart(nullptr),
    cass(nullptr),
    cia1(nullptr),
    cia2(nullptr),
    host(nullptr),
    cpu(nullptr),
    dataBusLatch(nullptr),
    executionHistory(nullptr),
    iecBus(nullptr),
    ieee488Bus(nullptr),
    inputMgr(nullptr),
    irq(nullptr),
    keyb(nullptr),
    pla(nullptr),
    reu(nullptr),
    sid(nullptr),
    sidController(nullptr),
    swiftLink(nullptr),
    turbo232(nullptr),
    userPort(nullptr),
    vic(nullptr)
{

}

MLMonitorBackend::~MLMonitorBackend() = default;

void MLMonitorBackend::detachCartridge()
{
    if (host) host->setCartridgeAttached(false);
}

bool MLMonitorBackend::getCartridgeAttached()
{
    if (host) return host->getCartridgeAttached();
    else return false;
}

std::string MLMonitorBackend::dumpT64Entries() const
{
    if (!cass)
        return "CASSETTE not attached\n";

    if (!cass->isT64())
        return "Loaded tape is not a T64 image.\n";

    const auto& entries = cass->getT64Entries();

    if (entries.empty())
        return "T64 contains no valid entries.\n";

    const size_t selected = cass->getSelectedT64Entry();

    std::ostringstream out;

    out << "T64 entries:\n";

    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& entry = entries[i];

        out << (i == selected ? "> " : "  ")
            << i << ": "
            << entry.filename
            << "  $"
            << std::hex << std::uppercase
            << std::setw(4) << std::setfill('0')
            << entry.startAddress
            << "-$"
            << std::setw(4)
            << entry.endAddress
            << std::dec
            << "\n";
    }

    return out.str();
}

bool MLMonitorBackend::loadSelectedT64Entry()
{
    if (!cass)
        return false;

    if (!cass->isT64())
        return false;

    const T64LoadResult result = cass->t64LoadPrgIntoMemory();
    return result.success;
}

std::string MLMonitorBackend::vicDumpBackgroundRowDebug(int raster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    if (raster < 0 || raster >= maxRaster)
    {
        out << "Raster " << raster << " is out of range\n";
        return out.str();
    }

    bool usingPreviousFrame = false;

    const auto* snap = selectVicRowSnapshot(raster, usingPreviousFrame, vic->getCurrentRasterRowsForDebug(),
            vic->getLastFrameRasterRowsForDebug());

    if (!snap)
    {
        out << "No row-state snapshot available for raster " << raster << "\n";
        return out.str();
    }

    const char* snapSource = usingPreviousFrame ? "previous frame" : "current frame";

    const uint8_t d011 = snap->d011 & 0x7F;
    const uint8_t d016 = snap->d016 & 0x1F;
    const uint8_t rowD018 = snap->d018 & 0xFE;

    const uint16_t screenBase = vicScreenBaseFromD018(rowD018);
    const uint16_t rowCharBase = vicCharBaseFromD018(rowD018);
    const uint16_t bitmapBase = vicBitmapBaseFromD018(rowD018);

    const int fineY = d011 & 0x07;
    const int fineX = d016 & 0x07;
    const int matrixRow = snap->vcBase / 40;
    const int vmliRow = snap->vmliBase / 40;
    const uint8_t internalRc = static_cast<uint8_t>(snap->rc & 0x07);
    const uint8_t displayRc = static_cast<uint8_t>(snap->displayRc & 0x07);
    const uint8_t yInChar = displayRc;

    out << "Background Row Debug\n";
    out << "--------------------\n";
    out << "snapshot: " << snapSource << "\n";
    out << "raster: " << raster << "\n";
    out << "mode: " << vicModeNameFromRegisters(d011, d016) << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D011: $" << std::setw(2) << static_cast<int>(d011)
        << std::dec
        << " fineY=" << fineY
        << " RSEL=" << (((d011 & 0x08) != 0) ? 25 : 24)
        << " DEN=" << (((d011 & 0x10) != 0) ? 1 : 0)
        << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D016: $" << std::setw(2) << static_cast<int>(d016)
        << std::dec
        << " fineX=" << fineX
        << " CSEL=" << (((d016 & 0x08) != 0) ? 40 : 38)
        << " MCM=" << (((d016 & 0x10) != 0) ? 1 : 0)
        << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D018 row-latched: $" << std::setw(2) << static_cast<int>(rowD018) << "\n";
    out << "screenBase: $" << std::setw(4) << screenBase << "\n";
    out << "rowCharBase: $" << std::setw(4) << rowCharBase << "\n";
    out << "bitmapBase:  $" << std::setw(4) << bitmapBase << "\n";

    out << std::dec << std::setfill(' ');

    out << "firstBadlineY: " << snap->firstBadlineY << "\n";
    out << "vcBase: " << snap->vcBase << "\n";
    out << "matrixRow: " << matrixRow << "\n";
    out << "vmliBase: " << snap->vmliBase << "\n";
    out << "vmliRow: " << vmliRow << "\n";
    out << "vmliFetchIndex: " << static_cast<int>(snap->vmliFetchIndex) << "\n";
    out << "rc: " << static_cast<int>(internalRc) << "\n";
    out << "displayRc: " << static_cast<int>(displayRc) << "\n";
    out << "yInChar: " << static_cast<int>(yInChar) << "\n";
    out << "badLine: " << (snap->badLine ? 1 : 0) << "\n";
    out << "badLineSampled: " << (snap->badLineSampled ? 1 : 0) << "\n";

    out << "\n";
    out << "  col  x    scrAddr scr color d018 charBase charAddr bits\n";
    out << "  --------------------------------------------------------\n";

    const int columns = vic->getBackgroundMatrixColumnsForDebug();
    const int x0 = vic->getBackground40ColX0ForDebug();
    const uint16_t colorBase = vic->getColorMemoryStartForDebug();

    for (int col = 0; col < columns; ++col)
    {
        const int matrixOffset = snap->vmliBase + col;
        const uint16_t screenAddr = static_cast<uint16_t>(screenBase + (matrixOffset & 0x03FF));
        const uint8_t screenByte = vic ? vic->vicReadForDebug(screenAddr, raster) : 0xFF;
        const uint16_t colorAddr = static_cast<uint16_t>(colorBase + (matrixOffset & 0x03FF));
        const uint8_t colorByte = vic ? static_cast<uint8_t>(vic->vicReadColorForDebug(colorAddr) & 0x0F) : 0x0F;
        const int colX = x0 + fineX + (col * 8);
        const uint8_t colD018 = vic->d018ForRasterPixelXForDebug(raster, colX, usingPreviousFrame) & 0xFE;
        const uint16_t colCharBase = vicCharBaseFromD018(colD018);
        const uint16_t charAddr = static_cast<uint16_t>(colCharBase + (static_cast<uint16_t>(screenByte) * 8) + yInChar);
        const uint8_t rowBits = vic ? vic->vicReadForDebug(charAddr, raster) : 0x00;

        out << "  "
            << std::dec << std::setw(3) << col
            << "  "
            << std::setw(3) << colX
            << "  $"
            << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << screenAddr
            << "   $"
            << std::setw(2) << static_cast<int>(screenByte)
            << "  $"
            << std::setw(2) << static_cast<int>(colorByte)
            << "   $"
            << std::setw(2) << static_cast<int>(colD018)
            << "   $"
            << std::setw(4) << colCharBase
            << "   $"
            << std::setw(4) << charAddr
            << "    $"
            << std::setw(2) << static_cast<int>(rowBits);

        if (rowBits != 0)
            out << "  *";

        out << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }

    return out.str();
}

std::string MLMonitorBackend::vicDumpBackgroundCellDebug(int raster, int col) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    const int maxRaster = vic->getMaxRasterLinesForDebug();
    const int columns = vic->getBackgroundMatrixColumnsForDebug();

    if (raster < 0 || raster >= maxRaster)
    {
        out << "Raster " << raster << " is out of range\n";
        return out.str();
    }

    if (col < 0 || col >= columns)
    {
        out << "Column " << col << " is out of range\n";
        return out.str();
    }

    bool usingPreviousFrame = false;

    const auto* snap = selectVicRowSnapshot(raster, usingPreviousFrame, vic->getCurrentRasterRowsForDebug(),
            vic->getLastFrameRasterRowsForDebug());

    if (!snap)
    {
        out << "No row-state snapshot available for raster " << raster << "\n";
        return out.str();
    }

    const char* snapSource = usingPreviousFrame ? "previous frame" : "current frame";

    const uint8_t d011 = snap->d011 & 0x7F;
    const uint8_t d016 = snap->d016 & 0x1F;
    const uint8_t d018 = snap->d018 & 0xFE;

    const uint16_t screenBase = vicScreenBaseFromD018(d018);
    const uint16_t charBase = vicCharBaseFromD018(d018);
    const uint16_t bitmapBase = vicBitmapBaseFromD018(d018);

    const int fineY = d011 & 0x07;
    const int fineX = d016 & 0x07;

    const int matrixRow = snap->vcBase / 40;
    const int vmliRow = snap->vmliBase / 40;
    const int matrixOffset = snap->vmliBase + col;

    const uint16_t screenAddr = static_cast<uint16_t>(screenBase + (matrixOffset & 0x03FF));
    const uint8_t screenByte = vic ? vic->vicReadForDebug(screenAddr, raster) : 0xFF;

    const uint16_t colorAddr = static_cast<uint16_t>(vic->getColorMemoryStartForDebug() + (matrixOffset & 0x03FF));
    const uint8_t colorByte = vic ? static_cast<uint8_t>(vic->vicReadColorForDebug(colorAddr) & 0x0F) : 0x0F;

    const uint8_t internalRc = static_cast<uint8_t>(snap->rc & 0x07);
    const uint8_t displayRc = static_cast<uint8_t>(snap->displayRc & 0x07);
    const uint8_t yInChar = displayRc;

    const uint16_t charAddr = static_cast<uint16_t>(charBase + (static_cast<uint16_t>(screenByte) * 8) + yInChar);

    const uint8_t rowBits = vic ? vic->vicReadForDebug(charAddr, raster) : 0x00;

    out << "Background Cell Debug\n";
    out << "---------------------\n";
    out << "snapshot: " << snapSource << "\n";
    out << "raster: " << raster << "\n";
    out << "col: " << col << "\n";
    out << "mode: " << vicModeNameFromRegisters(d011, d016) << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D011: $" << std::setw(2) << static_cast<int>(d011)
        << std::dec
        << " fineY=" << fineY
        << " RSEL=" << (((d011 & 0x08) != 0) ? 25 : 24)
        << " DEN=" << (((d011 & 0x10) != 0) ? 1 : 0)
        << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D016: $" << std::setw(2) << static_cast<int>(d016)
        << std::dec
        << " fineX=" << fineX
        << " CSEL=" << (((d016 & 0x08) != 0) ? 40 : 38)
        << " MCM=" << (((d016 & 0x10) != 0) ? 1 : 0)
        << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "D018: $" << std::setw(2) << static_cast<int>(d018) << "\n";
    out << "screenBase: $" << std::setw(4) << screenBase << "\n";
    out << "charBase:   $" << std::setw(4) << charBase << "\n";
    out << "bitmapBase: $" << std::setw(4) << bitmapBase << "\n";

    out << std::dec << std::setfill(' ');

    out << "firstBadlineY: " << snap->firstBadlineY << "\n";
    out << "vcBase: " << snap->vcBase << "\n";
    out << "matrixRow: " << matrixRow << "\n";
    out << "vmliBase: " << snap->vmliBase << "\n";
    out << "vmliRow: " << vmliRow << "\n";
    out << "vmliFetchIndex: " << static_cast<int>(snap->vmliFetchIndex) << "\n";
    out << "rc: " << static_cast<int>(internalRc) << "\n";
    out << "displayRc: " << static_cast<int>(displayRc) << "\n";
    out << "yInChar: " << static_cast<int>(yInChar) << "\n";
    out << "displayEnabled: " << (snap->displayEnabled ? 1 : 0) << "\n";
    out << "displayEnabledNext: " << (snap->displayEnabledNext ? 1 : 0) << "\n";
    out << "badLine: " << (snap->badLine ? 1 : 0) << "\n";
    out << "badLineSampled: " << (snap->badLineSampled ? 1 : 0) << "\n";

    out << std::hex << std::uppercase << std::setfill('0');

    out << "screenAddr: $" << std::setw(4) << screenAddr << "\n";
    out << "screenByte: $" << std::setw(2) << static_cast<int>(screenByte) << "\n";
    out << "colorAddr:  $" << std::setw(4) << colorAddr << "\n";
    out << "colorByte:  $" << std::setw(2) << static_cast<int>(colorByte) << "\n";
    out << "charAddr:   $" << std::setw(4) << charAddr << "\n";
    out << "rowBits:    $" << std::setw(2) << static_cast<int>(rowBits) << "\n";

    out << std::dec << std::nouppercase << std::setfill(' ');

    return out.str();
}

std::string MLMonitorBackend::vicDumpAllRasterEvents() const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    const auto& currentEvents = vic->getCurrentRasterEventsForDebug();
    const auto& previousEvents = vic->getLastFrameRasterEventsForDebug();

    const std::vector<Vic::RasterEventRecord>* events = &previousEvents;
    const char* sourceName = "previous frame";

    if (events->empty() && !currentEvents.empty())
    {
        events = &currentEvents;
        sourceName = "current frame";
    }

    out << "All Raster Events (" << sourceName << ")\n";
    out << "-------------------------------------\n";
    out << "Total events: " << events->size() << "\n";
    out << "  raster  type                    cycle  x     addr   old  new  detail\n";

    if (events->empty())
    {
        out << "No recorded events.\n";
        return out.str();
    }

    for (const auto& e : *events)
    {
        out << "  "
            << std::dec << std::setw(6) << e.raster
            << "  "
            << std::left << std::setw(22) << vicRasterEventKindName(e.kind)
            << std::right
            << std::setw(5) << e.cycle
            << "  "
            << std::setw(4) << vic->rasterEventPixelXForDebug(e.cycle)
            << "  $"
            << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << e.address
            << "  $"
            << std::setw(2) << static_cast<int>(e.oldValue)
            << "   $"
            << std::setw(2) << static_cast<int>(e.newValue)
            << std::dec << std::nouppercase << std::setfill(' ');

        const std::string detail = vicRasterEventDetail(e);
        if (!detail.empty())
            out << "  " << detail;

        out << "\n";
    }

    return out.str();
}

std::string MLMonitorBackend::vicDumpRasterEventsSummary() const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    auto summarize = [&](const char* name, const std::vector<Vic::RasterEventRecord>& events)
    {
        out << name << ": " << events.size() << " events\n";

        if (events.empty())
            return;

        int minRaster = vic->getMaxRasterLinesForDebug();
        int maxRaster = -1;

        int color = 0;
        int control = 0;
        int rasterIrqTarget = 0;
        int control2 = 0;
        int memoryPointer = 0;
        int priority = 0;
        int mode = 0;
        int xexp = 0;
        int yexp = 0;
        int enable = 0;
        int spriteX = 0;

        for (const auto& e : events)
        {
            minRaster = std::min(minRaster, e.raster);
            maxRaster = std::max(maxRaster, e.raster);

            switch (e.kind)
            {
                case Vic::RasterEventKind::Color:            ++color; break;
                case Vic::RasterEventKind::Control:          ++control; break;
                case Vic::RasterEventKind::RasterIRQTarget:  ++rasterIrqTarget; break;
                case Vic::RasterEventKind::Control2:         ++control2; break;
                case Vic::RasterEventKind::MemoryPointer:    ++memoryPointer; break;
                case Vic::RasterEventKind::SpritePriority:   ++priority; break;
                case Vic::RasterEventKind::SpriteMode:       ++mode; break;
                case Vic::RasterEventKind::SpriteXExpansion: ++xexp; break;
                case Vic::RasterEventKind::SpriteYExpansion: ++yexp; break;
                case Vic::RasterEventKind::SpriteEnable:     ++enable; break;
                case Vic::RasterEventKind::SpriteX:          ++spriteX; break;
            }
        }

        out << "  raster range: " << minRaster << " - " << maxRaster << "\n";
        out << "  Color: " << color << "\n";
        out << "  Control $D011: " << control << "\n";
        out << "  Raster IRQ target $D012: " << rasterIrqTarget << "\n";
        out << "  Control2 $D016: " << control2 << "\n";
        out << "  Memory ptr $D018: " << memoryPointer << "\n";
        out << "  Sprite priority: " << priority << "\n";
        out << "  Sprite mode: " << mode << "\n";
        out << "  Sprite X expansion: " << xexp << "\n";
        out << "  Sprite Y expansion: " << yexp << "\n";
        out << "  Sprite enable: " << enable << "\n";
        out << "  Sprite X position: " << spriteX << "\n";
    };

    out << "Raster Event Summary\n";
    out << "--------------------\n";
    summarize("Current frame", vic->getCurrentRasterEventsForDebug());
    summarize("Previous frame", vic->getLastFrameRasterEventsForDebug());

    return out.str();
}

std::string MLMonitorBackend::vicDumpRasterEvents(int raster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    if (raster < 0 || raster >= maxRaster)
    {
        out << "Raster " << raster << " is out of range\n";
        return out.str();
    }

    const auto& currentEvents = vic->getCurrentRasterEventsForDebug();
    const auto& previousEvents = vic->getLastFrameRasterEventsForDebug();

    const std::vector<Vic::RasterEventRecord>* events = &previousEvents;
    const char* sourceName = "previous frame";
    bool usingPreviousFrame = true;

    if (events->empty())
    {
        events = &currentEvents;
        sourceName = "current frame";
        usingPreviousFrame = false;
    }

    out << "Raster Events for line " << raster
        << " (" << sourceName << ")\n";
    out << "--------------------------------\n";
    out << "Total events in " << sourceName << ": " << events->size() << "\n";
    out << "  type                    cycle  x     addr   old  new  detail\n";

    bool any = false;

    for (const auto& e : *events)
    {
        if (e.raster != raster)
            continue;

        any = true;

        out << "  "
            << std::left << std::setw(22) << vicRasterEventKindName(e.kind)
            << std::right
            << std::dec << std::setw(5) << e.cycle
            << "  "
            << std::setw(4) << vic->rasterEventPixelXForDebug(e.cycle)
            << "  $"
            << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << e.address
            << "  $"
            << std::setw(2) << static_cast<int>(e.oldValue)
            << "   $"
            << std::setw(2) << static_cast<int>(e.newValue)
            << std::dec << std::nouppercase << std::setfill(' ');

        const std::string detail = vicRasterEventDetail(e);
        if (!detail.empty())
            out << "  " << detail;

        const std::string rowDetail =
            vicRasterRowStateDetailFromVectors(
                e.raster,
                usingPreviousFrame,
                vic->getCurrentRasterRowsForDebug(),
                vic->getLastFrameRasterRowsForDebug(),
                maxRaster
            );

        if (!rowDetail.empty())
            out << "  " << rowDetail;

        out << "\n";
    }

    if (!any)
        out << "No recorded events on this raster.\n";

    return out.str();
}

std::string MLMonitorBackend::vicDumpRasterRowState(int raster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    out << "Raster Row State for line " << raster << " (previous frame)\n";
    out << "----------------------------------------\n";

    const std::string detail =
        vicRasterRowStateDetailFromVectors(
            raster,
            true,
            vic->getCurrentRasterRowsForDebug(),
            vic->getLastFrameRasterRowsForDebug(),
            vic->getMaxRasterLinesForDebug()
        );

    if (detail.empty())
        out << "No row-state snapshot available.\n";
    else
        out << detail << "\n";

    return out.str();
}

std::string MLMonitorBackend::VicDumpBadlineTimelineAroundRaster(int centerRaster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream oss;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    const auto& currentRows = vic->getCurrentRasterRowsForDebug();
    const auto& previousRows = vic->getLastFrameRasterRowsForDebug();

    oss << "Bad-line timeline around raster " << centerRaster << "\n";
    oss << "------------------------------------------------------------\n";
    oss << "Raster  D011  DEN  YSC  Bad  LatchedBad  Disp  DispNext  RC  VCBase  VMLIBase  VMLIIdx\n";

    for (int r = centerRaster - 8; r <= centerRaster + 8; ++r)
    {
        if (r < 0 || r >= maxRaster)
            continue;

        const Vic::RasterRowStateSnapshot* s = nullptr;

        if (r < static_cast<int>(previousRows.size()) && previousRows[r].valid)
            s = &previousRows[r];
        else if (r < static_cast<int>(currentRows.size()) && currentRows[r].valid)
            s = &currentRows[r];

        if (!s)
        {
            oss << std::setw(6) << r
                << "  --    --   --   "
                << (vic->isBadLineForDebug(r) ? 1 : 0)
                << "    --          --    --        --  --      --        --\n";
            continue;
        }

        const uint8_t d011 = s->d011 & 0x7F;
        const bool den = (d011 & 0x10) != 0;
        const int ysc = d011 & 0x07;

        oss << std::setw(6) << r
            << "  $"
            << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
            << static_cast<int>(d011)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "    "
            << (den ? 1 : 0)
            << "    "
            << ysc
            << "    "
            << (vic->isBadLineForDebug(r) ? 1 : 0)
            << "       "
            << (s->badLineSampled ? 1 : 0)
            << "          "
            << (s->displayEnabled ? 1 : 0)
            << "         "
            << (s->displayEnabledNext ? 1 : 0)
            << "    "
            << static_cast<int>(s->rc)
            << "  "
            << s->vcBase
            << "      "
            << s->vmliBase
            << "        "
            << static_cast<int>(s->vmliFetchIndex)
            << "\n";
    }

    return oss.str();
}

std::string MLMonitorBackend::vicDumpBorderWindowAroundCurrentRaster() const
{
    if (!vic)
        return "VIC not available\n";

    return vicDumpBorderWindowAroundRaster(
        static_cast<int>(vic->getCurrentRaster())
    );
}

std::string MLMonitorBackend::vicDumpBorderWindowAroundRaster(int centerRaster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream oss;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    oss << "VIC border window around raster " << centerRaster << "\n";
    oss << "------------------------------------------------------------\n";
    oss << "Raster  Vert  OpenX  CloseX  TopOpen  BottomClose  InWindow  D011  D016\n";

    for (int r = centerRaster - 8; r <= centerRaster + 8; ++r)
    {
        if (r < 0 || r >= maxRaster)
            continue;

        const auto s = vic->getBorderRasterDebugSnapshot(r);

        if (!s.valid)
            continue;

        oss << std::setw(6) << s.raster
            << "  "
            << (s.latchedVerticalBorder ? 1 : 0)
            << "     "
            << std::setw(5) << s.latchedBorderOpenX
            << "  "
            << std::setw(6) << s.latchedBorderCloseX
            << "  "
            << std::setw(7) << s.verticalTopOpen
            << "  "
            << std::setw(11) << s.verticalBottomClose
            << "  "
            << std::setw(8) << (s.withinVerticalDisplayWindow ? 1 : 0)
            << "  $"
            << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
            << static_cast<int>(s.d011)
            << "  $"
            << std::setw(2)
            << static_cast<int>(s.d016)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }

    return oss.str();
}

std::string MLMonitorBackend::vicDumpRasterFetchMap(int raster) const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream out;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    if (raster < 0 || raster >= maxRaster)
    {
        out << "Invalid raster: " << raster << "\n";
        return out.str();
    }

    out << "VIC Raster Fetch Map\n\n";
    out << "Raster: " << raster << "\n";

    const bool badLine = vic->isBadLineForDebug(raster);
    out << "Badline: " << (badLine ? "Yes" : "No") << "\n\n";

    out << "Cyc BA AEC Phi1 Owner Phi2 Owner Fetch         Mtx Spr Byt Flags\n";

    for (int c = 0; c < vic->getCyclesPerLineForDebug(); ++c)
    {
        const auto slot = vic->cycleSlotFor(raster, c);

        // Cycle number
        out << std::right << std::setfill('0') << std::setw(2) << c << std::setfill(' ') << "  ";

        // BA / AEC
        out << (slot.baLow ? "L" : "H") << "  " << (slot.aecLow ? "L" : "H") << "   ";

        // Phi1 owner
        out << std::left << std::setw(10) << ownerName(slot.phi1BusOwner) << " ";

        // Phi2 owner
        out << std::left << std::setw(10) << ownerName(slot.phi2BusOwner) << " ";

        // Fetch kind
        out << std::left << std::setw(12) << vicFetchKindName(slot.fetchKind) << " ";

        // Matrix index
        if (slot.matrixFetchIndex >= 0)
            out << std::right << std::setw(3) << slot.matrixFetchIndex;
        else
            out << "  -";

        out << " ";

        // Sprite index
        if (slot.spriteIndex >= 0)
            out << std::right << std::setw(3) << slot.spriteIndex;
        else
            out << "  -";

        out << " ";

        // Sprite byte index
        if (slot.spriteByteIndex >= 0)
            out << std::right << std::setw(3) << slot.spriteByteIndex;
        else
            out << "  -";

        out << " " << cycleSlotMarkers(slot) << "\n";
    }

    return out.str();
}

std::string MLMonitorBackend::vicDumpSpriteDmaState() const
{
    if (!vic)
        return "VIC not available\n";

    std::ostringstream oss;

    const auto snap = vic->getSpriteDebugSnapshot();

    oss << "Sprite DMA / output state\n";
    oss << "------------------------------------------------------------\n";
    oss << "Raster=" << snap.currentRaster
        << " Cycle=" << snap.currentCycle
        << " D015=$" << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(snap.d015)
        << " D017=$" << std::setw(2) << static_cast<int>(snap.d017)
        << " D01B=$" << std::setw(2) << static_cast<int>(snap.d01b)
        << " D01C=$" << std::setw(2) << static_cast<int>(snap.d01c)
        << " D01D=$" << std::setw(2) << static_cast<int>(snap.d01d)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n\n";

    oss << "Spr En  Y    X    DMA RowLat YExp MC MCBase Row CurRow Ptr  DataBase "
           "ShiftBytes       FetchAddr             RowPrep XStart Width OutBit Rep Mode@X Exp@X En@X\n";

    for (int i = 0; i < 8; ++i)
    {
        const auto& sp = snap.sprites[i];

        oss << std::setw(3) << i << " "
            << " " << (sp.enabled ? 1 : 0) << "  "
            << std::setw(3) << sp.y << "  "
            << std::setw(4) << sp.x << "   "
            << (sp.dmaActive ? 1 : 0) << "     "
            << (sp.rowDataLatched ? 1 : 0) << "     "
            << (sp.yExpandFlipFlop ? 1 : 0) << "   "
            << std::setw(2) << static_cast<int>(sp.mc) << "   "
            << std::setw(2) << static_cast<int>(sp.mcBase) << "     "
            << std::setw(2) << sp.row << "    "
            << std::setw(2) << sp.currentRow << "   "
            << "$" << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
            << static_cast<int>(sp.pointerByte)
            << "  $"
            << std::setw(4) << static_cast<int>(sp.dataBase)
            << "   $"
            << std::setw(2) << static_cast<int>(sp.shift0)
            << " $"
            << std::setw(2) << static_cast<int>(sp.shift1)
            << " $"
            << std::setw(2) << static_cast<int>(sp.shift2)
            << "   $"
            << std::setw(4) << static_cast<int>(sp.lastFetchAddr0)
            << " $"
            << std::setw(4) << static_cast<int>(sp.lastFetchAddr1)
            << " $"
            << std::setw(4) << static_cast<int>(sp.lastFetchAddr2)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "      "
            << (sp.rowPrepared ? 1 : 0) << "      "
            << std::setw(4) << sp.outputXStart << "   "
            << std::setw(3) << sp.outputWidth << "    "
            << std::setw(2) << sp.outputBit << "   "
            << std::setw(2) << sp.outputRepeat << "      "
            << (sp.multicolorAtX ? 1 : 0) << "     "
            << (sp.xExpandedAtX ? 1 : 0) << "    "
            << (sp.enabledAtX ? 1 : 0)
            << "\n";
    }

    oss << "\nNotes:\n";
    oss << "  Row = mcBase / 3. CurRow tracks physical raster line in Y-expanded mode.\n";
    oss << "  RowLat means rowDataLatched: a 3-byte sprite row is available for output.\n";
    oss << "  Mode@X / Exp@X / En@X are sampled at the sprite's current X start.\n";
    oss << "  ShiftBytes are the currently latched 3-byte sprite row.\n";
    oss << "  FetchAddr shows the VIC-relative addresses used for the three row-byte fetches.\n";

    oss << "\nLast collision timing:\n";

    if (snap.spriteSpriteCollision.valid)
    {
        oss << "  sprite-sprite:"
            << " raster=" << snap.spriteSpriteCollision.raster
            << " x=" << snap.spriteSpriteCollision.x
            << " cycle=" << snap.spriteSpriteCollision.cycle
            << " bits=$"
            << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
            << static_cast<int>(snap.spriteSpriteCollision.bits)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }
    else
    {
        oss << "  sprite-sprite: none\n";
    }

    if (snap.spriteBackgroundCollision.valid)
    {
        oss << "  sprite-background:"
            << " raster=" << snap.spriteBackgroundCollision.raster
            << " x=" << snap.spriteBackgroundCollision.x
            << " cycle=" << snap.spriteBackgroundCollision.cycle
            << " bits=$"
            << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
            << static_cast<int>(snap.spriteBackgroundCollision.bits)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }
    else
    {
        oss << "  sprite-background: none\n";
    }

    return oss.str();
}

std::string MLMonitorBackend::vicDumpCurrentCycleDebug() const
{
    if (!vic)
        return "VIC not available\n";

    return vicDumpCycleDebugFor(
        static_cast<int>(vic->getCurrentRaster()),
        vic->getCurrentCycleForDebug()
    );
}

std::string MLMonitorBackend::vicDumpCycleDebugFor(int raster, int cycle) const
{
    if (!vic)
        return "VIC not available\n";

    const auto s = vic->getCycleDebugSnapshot(raster, cycle);

    if (!s.valid)
        return s.error;

    const auto& slot = s.slot;

    const bool spriteSlotActive =
        slot.spriteIndex >= 0 &&
        slot.spriteIndex < 8 &&
        s.sprite.valid &&
        s.sprite.active;

    const bool ptrMismatch =
        spriteSlotActive &&
        vicFetchKindIsSpritePointer(slot.fetchKind) &&
        slot.phi1BusOwner != Vic::BusOwner::SpritePointer &&
        slot.phi2BusOwner != Vic::BusOwner::SpritePointer;

    const bool dataMismatch =
        spriteSlotActive &&
        vicFetchKindIsSpriteData(slot.fetchKind) &&
        slot.phi1BusOwner != Vic::BusOwner::SpriteData &&
        slot.phi2BusOwner != Vic::BusOwner::SpriteData;

    std::ostringstream out;

    out << "VIC Cycle Debug\n\n";
    out << "Current raster: " << s.currentRaster << "\n";
    out << "Current cycle : " << s.currentCycle << "\n";
    out << "Live sample   : " << (s.liveSample ? "Yes" : "No") << "\n";

    if (!s.liveSample)
    {
        out << "NOTE: Fetch/owner/BA/AEC are calculated for the requested raster/cycle, "
            << "but VC/RC/VMLI/sprite DMA fields are current live state.\n";
    }

    out << "Raster: " << s.requestedRaster << "\n";
    out << "Cycle : " << s.requestedCycle << "\n";
    out << "Fetch : " << vicFetchKindName(slot.fetchKind) << "\n";
    out << "Phi1 Owner: " << vicBusOwnerName(slot.phi1BusOwner) << "\n";
    out << "Phi2 Owner: " << vicBusOwnerName(slot.phi2BusOwner) << "\n";
    out << "Badline active: " << (s.badLine ? "Yes" : "No") << "\n";
    out << "Badline live  : " << (s.liveBadLine ? "Yes" : "No") << "\n";
    out << "Badline DMA start cycle: " << s.badLineDmaStartCycle << "\n";
    out << "Badline fetch index    : " << int(s.badLineFetchIndex) << "\n";

    out << "C-access latch valid   : " << (s.cAccessLatchValid ? "Yes" : "No") << "\n";

    out << "C-access latch index   : " << s.cAccessLatchIndex << "\n";

    out << "C-access screen latch  : $"
        << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(s.cAccessScreenLatch)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";

    out << "C-access color latch   : $"
        << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(s.cAccessColorLatch)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";

    out << "G-access latch valid   : " << (s.graphicsLatchValid ? "Yes" : "No") << "\n";

    out << "G-access latch index   : " << s.graphicsLatchIndex << "\n";

    out << "Graphics reload column : " << s.graphicsReloadColumn << "\n";
    out << "Graphics reload X      : " << s.graphicsReloadX << "\n";

    out << "Live VC    : " << s.liveVc << "\n";
    out << "Live VCBASE: " << s.liveVcBase << "\n";
    out << "Live VMLI  : " << int(s.liveVmliFetchIndex) << "\n";
    out << "Live RC    : " << int(s.liveRc) << "\n";

    out << "Refresh cycle : " << (slot.refresh ? "Yes" : "No") << "\n";

    out << "Refresh counter: $"
        << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(s.liveRefreshCounter)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";

    if (slot.refresh)
    {
        out << "Refresh address: $"
            << std::hex << std::uppercase
            << std::setw(4) << std::setfill('0')
            << static_cast<int>(s.refreshAddress)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }

    out << "BA    : " << (slot.baLow ? "Low" : "High") << "\n";
    out << "AEC   : " << (slot.aecLow ? "Low" : "High") << "\n";
    out << "CPU bus stolen: " << (slot.cpuBusStolen ? "Yes" : "No") << "\n";

    out << "Badline:"
        << " warning=" << bit(slot.badlineWarning)
        << " steal=" << bit(slot.badlineSteal)
        << " hold=" << bit(slot.badlineBAHold)
        << "\n";

    out << "Sprite:"
        << " index=" << slot.spriteIndex
        << " byte=" << slot.spriteByteIndex
        << " warning=" << bit(slot.spriteWarning)
        << " baHold=" << bit(slot.spriteBAHold)
        << " aecSteal=" << bit(slot.spriteAECSteal)
        << "\n";;

    if (s.sprite.valid)
    {
        out << "Sprite DMA detail:"
            << " active=" << bit(s.sprite.active)
            << " mc=" << int(s.sprite.mc)
            << " mcBase=" << int(s.sprite.mcBase)
            << " row=" << s.sprite.currentRow
            << " rowLatched=" << bit(s.sprite.rowLatched)
            << " ptr=$" << std::hex << std::uppercase
            << std::setw(2) << std::setfill('0') << int(s.sprite.pointerByte)
            << " dataBase=$"
            << std::setw(4) << int(s.sprite.dataBase)
            << std::dec << std::nouppercase << std::setfill(' ')
            << "\n";
    }

    out << "Refresh: " << bit(slot.refresh) << "\n";
    out << "Raster IRQ:"
    << " sample=" << bit(slot.rasterIrqSample)
    << " target=" << s.rasterIrqTarget
    << " inRange=" << bit(s.rasterIrqTargetInRange)
    << " match=" << bit(s.rasterIrqCompareMatch)
    << " enabled=" << bit(s.rasterIrqEnabled)
    << " pending=" << bit(s.rasterIrqPending)
    << " line=" << bit(s.irqLineActiveNow)
    << "\n";

    out << "Graphics fetch index: " << slot.graphicsFetchIndex << "\n";
    out << "Matrix fetch index: " << slot.matrixFetchIndex << "\n";

    out << "DEN seen on $30: " << (s.denSeenOn30 ? "Yes" : "No") << "\n";
    out << "DEN@raster: " << (s.denAtRaster ? "On" : "Off") << "\n";

    out << "Live DisplayRow: " << s.liveDisplayRow << "\n";
    out << "FineY: " << int(s.fineY) << "\n";
    out << "FineX: " << int(s.fineX) << "\n";

    out << "BA src: "
        << (slot.badlineWarning ? "badline-warning " : "")
        << (slot.badlineSteal   ? "badline-steal "   : "")
        << (slot.badlineBAHold  ? "badline-hold "    : "")
        << (slot.spriteWarning  ? "sprite-warning "  : "")
        << (slot.spriteBAHold   ? "sprite-hold "     : "")
        << (slot.spriteAECSteal ? "sprite-aec-steal " : "")
        << ((!slot.badlineWarning &&
             !slot.badlineSteal &&
             !slot.badlineBAHold &&
             !slot.spriteWarning &&
             !slot.spriteBAHold &&
             !slot.spriteAECSteal) ? "none" : "")
        << "\n";

    out << "AEC src: "
        << (slot.badlineSteal   ? "badline-steal " : "")
        << (slot.spriteAECSteal ? "sprite-steal "  : "")
        << ((!slot.badlineSteal && !slot.spriteAECSteal) ? "none" : "")
        << "\n";

    if (ptrMismatch)
        out << "WARNING: sprite pointer fetch does not have SpritePointer bus owner\n";

    if (dataMismatch)
        out << "WARNING: sprite data fetch does not have SpriteData bus owner\n";

    out << "\nSprite DMA active:";
    bool any = false;
    for (int i = 0; i < 8; ++i)
    {
        if (s.spriteDmaActive[i])
        {
            out << " " << i;
            any = true;
        }
    }
    if (!any)
        out << " none";

    out << "\nSprite row latched:";
    any = false;
    for (int i = 0; i < 8; ++i)
    {
        if (s.spriteRowLatched[i])
        {
            out << " " << i;
            any = true;
        }
    }
    if (!any)
        out << " none";

    out << "\n";

    return out.str();
}

std::string MLMonitorBackend::vicDumpRegs(const std::string& group) const
{
    if (!vic)
        return "VIC not attached\n";

    const auto s = vic->getRegisterDebugSnapshot();

    std::ostringstream out;

    const auto showRaster =
        group == "all" || group == "raster";

    const auto showIrq =
        group == "all" || group == "irq";

    const auto showSprites =
        group == "all" || group == "sprites";

    const auto showLatch =
        group == "all" || group == "latch";

    const auto showCollisions =
        group == "all" || group == "collisions";

    const auto showColors =
        group == "all" || group == "colors";

    const auto showPos =
        group == "all" || group == "pos";

    if (showRaster)
    {
        const uint8_t rasterHi = (s.currentRaster >> 8) & 0x01;
        const uint8_t d011Read = (s.control & 0x7F) | (rasterHi << 7);

        out << "Raster and Control Registers:\n\n";

        out << "D011 = $" << hex2(d011Read)
            << "   (CTRL1: YSCROLL = " << int(s.control & 0x07)
            << ", 25row = " << ((s.control & 0x08) ? "Yes" : "No")
            << ", Screen = " << ((s.control & 0x10) ? "On" : "Off")
            << ", Bitmap = " << ((s.control & 0x20) ? "Yes" : "No")
            << ", ECM = " << ((s.control & 0x40) ? "Yes" : "No")
            << ", RasterHi = " << int(rasterHi) << ")\n";

        out << "D012 = $" << hex2(static_cast<uint8_t>(s.currentRaster & 0xFF))
            << "   (RASTER = " << std::dec << s.currentRaster << ")\n";

        out << "D016 = $" << hex2(s.control2)
            << "   (CTRL2: XSCROLL = " << int(s.control2 & 0x07)
            << ", 40COL = " << ((s.control2 & 0x08) ? "Yes" : "No")
            << ", Multicolor = " << ((s.control2 & 0x10) ? "Yes" : "No")
            << ")\n";

        out << "D018 = $" << hex2(s.memoryPointer)
            << "   (Memory Pointer)\n";

        out << "Raster IRQ target = " << s.rasterInterruptLine
            << " ($" << hex4(s.rasterInterruptLine) << ")\n\n";
    }

    if (showIrq)
    {
        out << "Interrupt Registers:\n\n";

        out << "D019 = $" << hex2(s.interruptStatus)
            << "   pending=$" << hex2(s.interruptStatus & 0x0F)
            << " irqFlag=" << ((s.interruptStatus & 0x80) ? 1 : 0)
            << "\n";

        out << "D01A = $" << hex2(s.interruptEnable & 0x0F)
            << "   enabled mask=$" << hex2(s.interruptEnable & 0x0F)
            << "\n";

        out << "IRQ line active = " << (s.irqLineActive ? "Yes" : "No") << "\n";
        out << "Compare cycle   = " << s.rasterIrqCompareCycle
            << "   Compare matched=" << (s.rasterIrqCompareMatched ? "Yes" : "No")
            << "\n";

        out << "Compare match   = " << (s.rasterCompareMatchesNow ? "Yes" : "No")
            << "   targetInRange=" << (s.rasterIrqTargetInRange ? 1 : 0)
            << "\n";

        out << "Last Raster IRQ Sample:\n";
        if (s.lastRasterIrqSample.valid)
        {
            out << "  reason=" << s.lastRasterIrqSample.reason
                << " raster=" << s.lastRasterIrqSample.raster
                << " cycle=" << s.lastRasterIrqSample.cycle
                << " visibleRaster=" << s.lastRasterIrqSample.visibleRaster
                << " target=" << s.lastRasterIrqSample.targetRaster
                << " targetInRange=" << (s.lastRasterIrqSample.targetInRange ? 1 : 0)
                << " matched=" << (s.lastRasterIrqSample.matched ? 1 : 0)
                << " sampledBefore=" << (s.lastRasterIrqSample.sampledBefore ? 1 : 0)
                << "\n";
        }
        else
        {
            out << "  none\n";
        }

        out << "\n";
    }

    if (showSprites)
    {
        out << "Sprite Control Registers:\n\n";

        out << "D015 = $" << hex2(s.spriteEnabled)
            << " (Enable Mask: " << std::bitset<8>(s.spriteEnabled) << ")\n";

        out << "D017 = $" << hex2(s.spriteYExpansion)
            << " (Y-Expand: " << std::bitset<8>(s.spriteYExpansion) << ")\n";

        out << "D01B = $" << hex2(s.spritePriority)
            << " (Priority: " << std::bitset<8>(s.spritePriority) << ")\n";

        out << "D01C = $" << hex2(s.spriteMultiColor)
            << " (Multicolor: " << std::bitset<8>(s.spriteMultiColor) << ")\n";

        out << "D01D = $" << hex2(s.spriteXExpansion)
            << " (X-Expand: " << std::bitset<8>(s.spriteXExpansion) << ")\n\n";
    }

    if (showLatch)
    {
        out << "Latched VIC Registers:\n\n";
        out << "Current raster = " << s.currentRaster << "\n";
        out << "D011 latch = $" << hex2(s.latchedD011) << "\n";
        out << "D016 latch = $" << hex2(s.latchedD016) << "\n";
        out << "D018 latch = $" << hex2(s.latchedD018) << "\n";
        out << "DD00 bank  = $" << hex4(s.latchedDD00) << "\n";
        out << "VIC bank   = $" << hex4(s.vicBankBase) << "\n";
        out << "Char base  = $" << hex4(s.charBase) << "\n";
        out << "Screen base= $" << hex4(s.screenBase) << "\n";
        out << "Bitmap base= $" << hex4(s.bitmapBase) << "\n\n";
    }

    if (showCollisions)
    {
        out << "Collision Registers:\n\n";
        out << "D01E = $" << hex2(s.spriteCollision)
            << " (Sprite/Sprite collision latch)\n";
        out << "D01F = $" << hex2(s.spriteDataCollision)
            << " (Sprite/Background collision latch)\n\n";
    }

    if (showColors)
    {
        out << "Color Registers:\n\n";

        out << "D020 = $" << hex2(s.borderColor)
            << " (" << c64ColorName(s.borderColor) << ") Border\n";

        out << "D021 = $" << hex2(s.backgroundColor0)
            << " (" << c64ColorName(s.backgroundColor0) << ") Background 0\n";

        for (int i = 0; i < 3; ++i)
        {
            out << "D0" << std::uppercase << std::hex << (0x22 + i)
                << " = $" << hex2(s.backgroundColor[i])
                << " (" << c64ColorName(s.backgroundColor[i])
                << ") Background " << std::dec << (i + 1) << "\n";
        }

        out << "D025 = $" << hex2(s.spriteMultiColor1)
            << " (" << c64ColorName(s.spriteMultiColor1) << ") Sprite multicolor 1\n";

        out << "D026 = $" << hex2(s.spriteMultiColor2)
            << " (" << c64ColorName(s.spriteMultiColor2) << ") Sprite multicolor 2\n";

        for (int i = 0; i < 8; ++i)
        {
            out << "D0" << std::uppercase << std::hex << (0x27 + i)
                << " = $" << hex2(s.spriteColors[i])
                << " (" << c64ColorName(s.spriteColors[i])
                << ") Sprite " << std::dec << i << "\n";
        }

        out << "\n";
    }

    if (showPos)
    {
        out << "Sprite Position Registers:\n\n";

        out << "D010 = $" << hex2(s.spriteXMsb)
            << " (X MSB mask: " << std::bitset<8>(s.spriteXMsb) << ")\n\n";

        for (int i = 0; i < 8; ++i)
        {
            const int x = int(s.spriteX[i]) |
                ((s.spriteXMsb & (1 << i)) ? 0x100 : 0);

            out << "Sprite " << i
                << ": X=" << std::setw(3) << x
                << " Y=" << std::setw(3) << int(s.spriteY[i])
                << "  raw D0" << std::uppercase << std::hex << std::setw(2)
                << std::setfill('0') << (i * 2)
                << "=$" << hex2(s.spriteX[i])
                << " D0" << std::setw(2) << (i * 2 + 1)
                << "=$" << hex2(s.spriteY[i])
                << std::dec << std::setfill(' ')
                << "\n";
        }

        out << "\n";
    }

    if (!showRaster && !showIrq && !showSprites && !showLatch &&
        !showCollisions && !showColors && !showPos)
    {
        out << "Unknown VIC register group: " << group << "\n";
    }

    return out.str();
}

std::string MLMonitorBackend::vicDumpBadlineState() const
{
    if (!vic)
        return "VIC not attached\n";

    const auto s = vic->getBadlineDebugSnapshot();

    std::ostringstream oss;

    oss << "VIC badline/display row state\n";
    oss << "  raster=" << s.raster
        << " cycle=" << s.cycle << "\n";

    oss << "  badLine=" << s.badLine
        << " badLineSampled=" << s.badLineSampled << "\n";

    oss << "  displayEnabled=" << s.displayEnabled
        << " displayEnabledNext=" << s.displayEnabledNext << "\n";

    oss << "  denSeenOn30=" << s.denSeenOn30
        << " firstBadlineY=" << s.firstBadlineY << "\n";


    oss << "  vcBase=" << s.vcBase
        << " vmliBase=" << s.vmliBase
        << " vmliFetchIndex=" << static_cast<int>(s.vmliFetchIndex)
        << " rc=" << static_cast<int>(s.rc) << "\n";

    return oss.str();
}

std::string MLMonitorBackend::vicDumpBorderState() const
{
    if (!vic)
        return "VIC not available\n";

    const auto s = vic->getRegisterDebugSnapshot();

    std::ostringstream oss;

    oss << "VIC border state\n";
    oss << "  raster=" << s.currentRaster
        << " cycle=" << s.currentCycle << "\n";

    oss << "  live verticalBorder="
        << (s.liveVerticalBorder ? "on" : "off")
        << " latched verticalBorder="
        << (s.latchedVerticalBorder ? "on" : "off")
        << " match="
        << ((s.liveVerticalBorder == s.latchedVerticalBorder) ? "yes" : "NO")
        << "\n";

    oss << "  horizontal border window:\n"
        << "    latched openX=" << s.latchedBorderOpenX
        << " closeX=" << s.latchedBorderCloseX << "\n"
        << "    mask innerX0=" << s.maskInnerX0
        << " innerX1=" << s.maskInnerX1 << "\n";

    oss << "  live border flags:"
        << " verticalBorder=" << (s.liveVerticalBorder ? "on" : "off")
        << " leftBorder=" << (s.liveLeftBorder ? "on" : "off")
        << " rightBorder=" << (s.liveRightBorder ? "on" : "off")
        << "\n";

    oss << "  live border window:"
        << " leftBorderOpenX=" << s.liveLeftBorderOpenX
        << " rightBorderCloseX=" << s.liveRightBorderCloseX
        << "\n";

    oss << "  latched RSEL=" << ((s.latchedD011 & 0x08) ? 1 : 0)
        << " latched CSEL=" << ((s.latchedD016 & 0x08) ? 1 : 0)
        << "\n";

    oss << "  latched D011=$"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(s.latchedD011)
        << " latched D016=$"
        << std::setw(2)
        << static_cast<int>(s.latchedD016)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";

    oss << "  live D011=$"
        << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << static_cast<int>(s.control)
        << " live D016=$"
        << std::setw(2)
        << static_cast<int>(s.control2)
        << std::dec << std::nouppercase << std::setfill(' ')
        << "\n";

    oss << "  verticalWindow topOpen=" << s.verticalTopOpen
        << " bottomClose=" << s.verticalBottomClose << "\n";

    oss << "  latched border:"
        << " verticalBorder=" << (s.latchedVerticalBorder ? "on" : "off")
        << " openX=" << s.latchedBorderOpenX
        << " closeX=" << s.latchedBorderCloseX
        << "\n";

    return oss.str();
}

std::string MLMonitorBackend::vicDumpMemory(uint16_t address, int count) const
{
    if (!vic)
        return "VIC not available\n";

    if (count <= 0)
        count = 16;

    std::ostringstream out;

    const int raster = static_cast<int>(vic->getCurrentRaster());

    for (int offset = 0; offset < count; offset += 16)
    {
        const uint16_t lineAddr =
            static_cast<uint16_t>(address + offset);

        out << "$"
            << std::hex << std::uppercase
            << std::setw(4) << std::setfill('0')
            << lineAddr
            << ": ";

        const int lineCount = std::min(16, count - offset);

        for (int i = 0; i < lineCount; ++i)
        {
            const uint16_t a =
                static_cast<uint16_t>(lineAddr + i);

            const uint8_t value =
                vic->vicReadForDebug(a, raster);

            out << std::setw(2)
                << static_cast<int>(value)
                << " ";
        }

        out << "\n";
    }

    out << std::dec
        << std::nouppercase
        << std::setfill(' ');

    return out.str();
}

void MLMonitorBackend::vicFFRaster(int targetRaster)
{
    if (!vic || !host)
        return;

    const int maxRaster = vic->getMaxRasterLinesForDebug();

    if (targetRaster < 0 || targetRaster >= maxRaster)
        return;

    while (static_cast<int>(vic->getCurrentRaster()) != targetRaster)
        host->tickCycle();
}

void MLMonitorBackend::enterMonitor()
{
    if (host) host->enterMonitor();
}

void MLMonitorBackend::coldReset()
{
    if (host) host->coldReset();
    else std::cerr << "Error: No Computer attached, cannot perform reset!\n";
}

void MLMonitorBackend::warmReset()
{
    if (host) host->warmReset();
    else std::cerr << "Error: No Computer attached, cannot perform reset!\n";
}

void MLMonitorBackend::irqForceOn()
{
    if (irq)
        irq->raiseIRQ(IRQLine::MONITOR);
}

void MLMonitorBackend::irqForceOff()
{
    if (irq)
        irq->clearIRQ(IRQLine::MONITOR);
}

void MLMonitorBackend::irqDisableAll()
{
    if (!vic || !cia1 || !cia2)
    {
        std::cerr << "MLMonitorBackend: IRQ devices not fully attached\n";
        return;
    }

    irqForceOff();

    snapshot.has = true;
    snapshot.vic  = vic->snapshotIRQs();
    snapshot.cia1 = cia1->snapshotIRQs();
    snapshot.cia2 = cia2->snapshotIRQs();

    vic->disableAllIRQs();
    cia1->disableAllIRQs();
    cia2->disableAllIRQs();

    irqClearAll();  // acknowledge anything pending after the mask change
}

void MLMonitorBackend::irqClearAll()
{
    if (!vic && !cia1 && !cia2) return;

    irqForceOff();

    vic->clearPendingIRQs();
    cia1->clearPendingIRQs();
    cia2->clearPendingIRQs();
}

void MLMonitorBackend::irqRestore()
{
    if (!vic && !cia1 && !cia2) return;
    if (!snapshot.has) return;

    irqForceOff();

    vic->restoreIRQs(snapshot.vic);
    cia1->restoreIRQs(snapshot.cia1);
    cia2->restoreIRQs(snapshot.cia2);

    snapshot.has = false;
}

std::string MLMonitorBackend::dumpLightPenState() const
{
    std::ostringstream oss;

    if (inputMgr)
        oss << inputMgr->dumpLightPenState();
    else
        oss << "InputManager not attached.\n";

    // CIA1 diagnostics
    oss << "\nCIA1\n";
    oss << "-----------------------------\n";

    if (cia1)
    {
        oss << "Last Sampled PB4:   "
            << (cia1->getLightPenPB4High() ? "High" : "Low")
            << "\n";
    }
    else
    {
        oss << "CIA1 not attached.\n";
    }

    // VIC-II diagnostics
    oss << "\nVIC-II\n";
    oss << "-----------------------------\n";

    if (!vic)
    {
        oss << "VIC-II not attached.\n";
        return oss.str();
    }

    oss << "Light Pen Input:    "
        << (vic->isLightPenInputHigh() ? "High" : "Low")
        << "\n";

    oss << "Trigger Scheduled:  "
        << (vic->isLightPenTriggerPending() ? "Yes" : "No")
        << "\n";

    oss << "Trigger Delay Dots: "
        << static_cast<int>(
            vic->getLightPenTriggerDotsRemaining())
        << "\n";

        oss << "Hardware Raster X:  "
        << vic->getLightPenHardwareX() << "\n";

    oss << "Current Raster X:   "
        << vic->getRasterDot() << "\n";

    oss << "Current Raster Y:   "
        << vic->getCurrentRaster() << "\n";

    oss << "Current Cycle:      "
        << vic->getCurrentCycleForDebug() << "\n";

    oss << "Latched X ($D013):  $"
        << hex2(vic->peekRegister(0xD013)) << "\n";

    oss << "Latched Y ($D014):  $"
        << hex2(vic->peekRegister(0xD014)) << "\n";

    oss << "Latched This Frame: "
        << (vic->isLightPenLatchedThisFrame()
            ? "Yes" : "No") << "\n";

    oss << "IRQ Pending:       "
        << ((vic->getIFR() & 0x08) ? "Yes" : "No")
        << "\n";

    oss << "IRQ Enabled:       "
        << ((vic->getIER() & 0x08) ? "Yes" : "No")
        << "\n";

    return oss.str();
}

bool MLMonitorBackend::lightPenSetAttached(bool attached)
{
    if (!inputMgr)
        return false;

    if (inputMgr->isLightPenAttached() != attached)
        inputMgr->setLightPenAttached(1, attached);

    return inputMgr->isLightPenAttached() == attached;
}

bool MLMonitorBackend::lightPenSetPosition(int x, int y)
{
    if (!inputMgr || !vic || !inputMgr->isLightPenAttached())
        return false;

    const int maxX = vic->getCyclesPerLineForDebug() * 8;
    const int maxY = vic->getMaxRasterLinesForDebug();

    if (x < 0 || x >= maxX || y < 0 || y >= maxY)
        return false;

    inputMgr->setLightPenPosition(static_cast<uint16_t>(x), static_cast<uint16_t>(y));

    return true;
}

bool MLMonitorBackend::lightPenSetPressed(bool pressed)
{
    if (!inputMgr || !inputMgr->isLightPenAttached())
        return false;

    inputMgr->setLightPenMonitorPressed(pressed);

    return true;
}

std::string MLMonitorBackend::dumpMouseState(int port) const
{
    if (!inputMgr)
        return "InputManager not attached.\n";

    return inputMgr->dumpMouseState(port);
}

std::string MLMonitorBackend::dumpPerformanceStats() const
{
    if (!host)
        return "Computer instance not attached.\n";

    const auto& stats = host->getPerformanceStats();

    const double targetFPS = host->getTargetFPS();
    const double targetClock = host->getCPUClockHz();

    const double actualFPS = stats.getFPS();
    const double actualClock = stats.getCyclesPerSecond();

    const double emulationSpeed = targetClock > 0.0 ? actualClock / targetClock * 100.0 : 0.0;

    std::ostringstream out;

    out << std::fixed << std::setprecision(3);

    out << "EMULATION PERFORMANCE\n";
    out << "----------------------------------------\n";

    out << "Timing:\n";

    out << "  Active time:          "
        << stats.totalActiveMs / 1000.0 << " s\n";

    out << "  Completed frames:     "
        << stats.frames << '\n';

    out << "  Executed cycles:      "
        << stats.cycles << '\n';

    out << "  Actual FPS:           "
        << actualFPS << '\n';

    out << "  Target FPS:           "
        << targetFPS << '\n';

    out << "  Actual cycles/sec:    "
        << actualClock << '\n';

    out << "  Target cycles/sec:    "
        << targetClock << '\n';

    out << "  Emulation speed:      "
        << emulationSpeed << "%\n";

    out << "\nFrame Processing:\n";

    out << "  Average execution:    "
        << stats.getAverageExecutionMs() << " ms\n";

    out << "  Maximum execution:    "
        << stats.maxExecutionMs << " ms\n";

    out << "  Maximum active frame: "
        << stats.maxActiveFrameMs << " ms\n";

    out << "  Target frame time:    "
        << (targetFPS > 0.0
            ? 1000.0 / targetFPS : 0.0)
        << " ms\n";

    out << "\nAudio Buffer:\n";

    out << "  Catch-up frames:      "
        << stats.catchupFrames << '\n';

    out << "  Catch-up percentage:  "
        << stats.getCatchupPercentage() << "%\n";

    out << "  Minimum buffered:     "
        << stats.getMinAudioBuffered() << '\n';

    out << "  Maximum buffered:     "
        << stats.maxAudioBuffered << '\n';

    out << "  Average buffered:     "
        << stats.getAverageAudioBuffered() << '\n';

    out << "  Buffer measurements:  "
        << stats.audioBufferMeasurements << '\n';

    return out.str();
}

bool MLMonitorBackend::resetPerformanceStats()
{
    if (!host)
        return false;

    host->resetPerformanceStats();

    return true;
}

bool MLMonitorBackend::startPerformanceProfiler()
{
    if (!host)
        return false;

    host->startPerformanceProfiler();

    return true;
}

bool MLMonitorBackend::stopPerformanceProfiler()
{
    if (!host)
        return false;

    host->stopPerformanceProfiler();

    return true;
}

bool MLMonitorBackend::resetPerformanceProfiler()
{
    if (!host)
        return false;

    host->resetPerformanceProfiler();

    return true;
}

std::string MLMonitorBackend::dumpPerformanceProfiler() const
{
    if (!host)
        return "Computer instance not attached.\n";

    const auto& profiler = host->getPerformanceProfiler();

    struct ProfileEntry
    {
        ProfileComponent component;
        const char* name;
    };

    const std::array<ProfileEntry, 13> components =
    {{
        { ProfileComponent::VICBegin,       "VIC-II Begin" },
        { ProfileComponent::VICPhi1,        "VIC-II Phi1" },
        { ProfileComponent::VICPhi2,        "VIC-II Phi2" },
        { ProfileComponent::VICEnd,         "VIC-II End" },
        { ProfileComponent::CPU,            "CPU / Bus" },
        { ProfileComponent::SID,            "SID" },
        { ProfileComponent::CIA1,           "CIA1" },
        { ProfileComponent::CIA2,           "CIA2" },
        { ProfileComponent::IECBus,         "IEC Bus" },
        { ProfileComponent::IEEE488Bus,     "IEEE-488 Bus" },
        { ProfileComponent::Cartridge,      "Cartridge Tick" },
        { ProfileComponent::LightPen,       "Light Pen" },
        { ProfileComponent::SerialDevices,  "Serial Devices" }
    }};

    std::vector<ProfileEntry> ranked(
        components.begin(),
        components.end());

    double totalNanoseconds = 0.0;

    for (const auto& entry : ranked)
    {
        totalNanoseconds += profiler
            .getStats(entry.component)
            .totalNanoseconds;
    }

    std::sort(
        ranked.begin(),
        ranked.end(),
        [&](const ProfileEntry& a, const ProfileEntry& b)
        {
            return profiler.getStats(a.component).totalNanoseconds >
                   profiler.getStats(b.component).totalNanoseconds;
        });

    std::ostringstream out;

    out << "COMPONENT PERFORMANCE PROFILE\n";
    out << "------------------------------------------------------------\n";

    out << "Status:           "
        << (profiler.isEnabled() ? "ACTIVE" : "STOPPED")
        << '\n';

    out << "Sampling interval: 1 in "
        << PerformanceProfiler::SAMPLE_INTERVAL
        << " cycles\n";

    out << "Sampled cycles:    "
        << profiler.getSampledCycles()
        << '\n';

    if (profiler.getSampledCycles() == 0)
    {
        out << "\nNo profiling samples collected.\n";
        return out.str();
    }

    out << '\n';

    out << std::left
        << std::setw(19) << "Component"
        << std::right
        << std::setw(12) << "Samples"
        << std::setw(12) << "Avg ns"
        << std::setw(12) << "Max ns"
        << std::setw(12) << "Share %"
        << '\n';

    out << std::string(67, '-') << '\n';

    out << std::fixed << std::setprecision(2);

    for (const auto& entry : ranked)
    {
        const auto& stats =
            profiler.getStats(entry.component);

        const double percentage =
            totalNanoseconds > 0.0
            ? stats.totalNanoseconds /
                totalNanoseconds * 100.0
            : 0.0;

        out << std::left
            << std::setw(19) << entry.name
            << std::right
            << std::setw(12) << stats.samples
            << std::setw(12) << stats.getAverageNanoseconds()
            << std::setw(12) << stats.maxNanoseconds
            << std::setw(12) << percentage
            << '\n';
    }

    // Combined VIC-II execution cost.
    const double vicNanoseconds =
        profiler.getStats(ProfileComponent::VICBegin).totalNanoseconds +
        profiler.getStats(ProfileComponent::VICPhi1).totalNanoseconds +
        profiler.getStats(ProfileComponent::VICPhi2).totalNanoseconds +
        profiler.getStats(ProfileComponent::VICEnd).totalNanoseconds;

    const double vicPercentage =
        totalNanoseconds > 0.0
        ? vicNanoseconds / totalNanoseconds * 100.0
        : 0.0;

    out << "\nSummary:\n";

    out << "  Combined VIC-II share: "
        << vicPercentage << "%\n";

    out << "  Total measured time:   "
        << totalNanoseconds / 1000000.0
        << " ms\n";

    const std::array<ProfileEntry, 5> vicComponents =
    {{
        { ProfileComponent::VICFrameInit,
          "Frame Initialization" },

        { ProfileComponent::VICSlotInitial,
          "Initial Cycle Slot" },

        { ProfileComponent::VICDecisionPhase,
          "Cycle Decision Phase" },

        { ProfileComponent::VICSlotRefresh,
          "Refresh Cycle Slot" },

        { ProfileComponent::VICBusArbitration,
          "Bus Arbitration" }
    }};

    double vicBeginTotal = 0.0;

    for (const auto& entry : vicComponents)
        vicBeginTotal += profiler.getStats(entry.component).totalNanoseconds;

    out << "\nVIC-II BEGIN CYCLE BREAKDOWN\n";
    out << std::string(75, '-') << '\n';

    out << std::left
        << std::setw(27) << "Operation"
        << std::right
        << std::setw(12) << "Samples"
        << std::setw(12) << "Avg ns"
        << std::setw(12) << "Max ns"
        << std::setw(12) << "Share %"
        << '\n';

    out << std::string(75, '-') << '\n';

    for (const auto& entry : vicComponents)
    {
        const auto& stats =
            profiler.getStats(entry.component);

        const double percentage =
            vicBeginTotal > 0.0
            ? stats.totalNanoseconds /
                vicBeginTotal * 100.0
            : 0.0;

        out << std::left
            << std::setw(27) << entry.name
            << std::right
            << std::setw(12) << stats.samples
            << std::setw(12) << stats.getAverageNanoseconds()
            << std::setw(12) << stats.maxNanoseconds
            << std::setw(12) << percentage
            << '\n';
    }

    return out.str();
}

void MLMonitorBackend::dumpPrinterList() const
{
    std::cout << "Attached Printers\n";
    std::cout << "--------------------------------\n";

    if (!iecBus)
    {
        std::cout << "IEC bus not attached.\n";
        return;
    }

    bool found = false;

    for (int device = 4; device <= 5; ++device)
    {
        Peripheral* peripheral = iecBus->getDevice(device);

        if (!peripheral || !peripheral->isPrinter())
            continue;

        const Printer* printer = peripheral->asPrinter();

        if (!printer)
            continue;

        std::cout
            << "Device " << device
            << " : " << printer->getPrinterModelName()
            << " ("
            << (printer->isOnline()
                ? "Online"
                : "Offline")
            << ")\n";

        found = true;
    }

    if (!found)
        std::cout << "No printers attached.\n";
}

void MLMonitorBackend::dumpPrinterStatus() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto& paper = printer->getOutput();

    std::cout << "Printer Summary\n";
    std::cout << "--------------------------------\n";

    std::cout << "Model:          "
              << printer->getPrinterModelName() << '\n';

    std::cout << "Device:         "
              << printer->getDeviceNumber() << '\n';

    std::cout << "Status:         "
              << (printer->isOnline()
                  ? "Online" : "Offline") << '\n';

    std::cout << "ROM loaded:     "
              << (printer->isROMLoaded()
                  ? "Yes" : "No") << '\n';

    std::cout << "Bytes received: "
              << printer->getPrintBuffer().size()
              << '\n';

    std::cout << "Pages:          "
              << paper.getPageCount() << '\n';

    std::cout << "Current page:   "
              << paper.getCurrentPageIndex() + 1
              << '\n';

    std::cout << "Paper size:     "
              << paper.getPageWidth()
              << " x "
              << paper.getPageHeight()
              << " dots\n";
}

void MLMonitorBackend::dumpPrinterROM() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto& charset = printer->getCharset();

    std::cout << "Printer Character ROM\n";
    std::cout << "--------------------------------\n";

    std::cout << "Loaded:     "
              << (charset.isLoaded()
                  ? "Yes" : "No") << '\n';

    std::cout << "ROM path:   "
              << charset.getROMPath() << '\n';

    std::cout << "Characters: "
              << charset.getCharacterCount() << '\n';

    std::cout << "Glyph size: "
              << charset.getCharacterWidth()
              << " x "
              << charset.getCharacterHeight()
              << " dots\n";
}

void MLMonitorBackend::dumpPrinterHead() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto* mps803 =
        dynamic_cast<const MPS803*>(printer);

    if (!mps803)
    {
        std::cout
            << "Printhead diagnostics unavailable "
            << "for this printer model.\n";

        return;
    }

    std::cout << "Printer Head Position\n";
    std::cout << "--------------------------------\n";

    std::cout << "X position: "
              << mps803->getPrintHeadX()
              << " dots\n";

    std::cout << "Y position: "
              << mps803->getPrintHeadY()
              << " dots\n";
}

void MLMonitorBackend::dumpPrinterModes() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto* mps803 =
        dynamic_cast<const MPS803*>(printer);

    if (!mps803)
    {
        std::cout
            << "Mode diagnostics unavailable "
            << "for this printer model.\n";

        return;
    }

    std::cout << "MPS-803 Operating Modes\n";
    std::cout << "--------------------------------\n";

    std::cout << "Character mode: "
              << (mps803->isBusinessMode()
                  ? "Lowercase/Business"
                  : "Uppercase/Graphics")
              << '\n';

    std::cout << "Graphics mode:  "
              << (mps803->isGraphicsMode()
                  ? "On" : "Off") << '\n';

    std::cout << "Reverse mode:   "
              << (mps803->isReverseMode()
                  ? "On" : "Off") << '\n';

    std::cout << "Double width:   "
              << (mps803->isDoubleWidth()
                  ? "On" : "Off") << '\n';

    std::cout << "Quote mode:     "
              << (mps803->isQuoteMode()
                  ? "On" : "Off") << '\n';

    std::cout << "Repeat count:   "
              << mps803->getGraphicsRepeatCount()
              << '\n';
}

void MLMonitorBackend::dumpPrinterIEC() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    std::cout << printer->dumpIECStatus();
}

void MLMonitorBackend::dumpPrinterPaper() const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto& paper = printer->getOutput();

    std::cout << "Virtual Printer Paper\n";
    std::cout << "--------------------------------\n";

    std::cout << "Width:        "
              << paper.getPageWidth() << " dots\n";

    std::cout << "Height:       "
              << paper.getPageHeight() << " dots\n";

    std::cout << "Page count:   "
              << paper.getPageCount() << '\n';

    std::cout << "Current page: "
              << paper.getCurrentPageIndex() + 1
              << '\n';

    std::cout << "\nPage Statistics\n";
    std::cout << "--------------------------------\n";

    for (std::size_t i = 0; i < paper.getPageCount(); ++i)
    {
        const auto& page = paper.getPage(i);

        const auto printedDots = std::count(page.pixels.begin(), page.pixels.end(), uint8_t{0});

        std::cout << "Page "
                  << i + 1
                  << ": "
                  << printedDots
                  << " printed dots\n";
    }
}

void MLMonitorBackend::dumpPrinterBuffer(std::size_t count) const
{
    const Printer* printer = resolvePrinter();

    if (!printer)
    {
        std::cout << "No printer attached.\n";
        return;
    }

    const auto& buffer = printer->getPrintBuffer();

    if (buffer.empty())
    {
        std::cout << "Printer buffer is empty.\n";
        return;
    }

    count = std::min(count, buffer.size());

    const std::size_t start =
        buffer.size() - count;

    std::ostringstream out;

    out << "Printer Received Data\n";
    out << "--------------------------------\n";

    out << "Total bytes: " << buffer.size() << '\n';
    out << "Showing:     " << count << " bytes\n\n";

    out << std::uppercase
        << std::hex
        << std::setfill('0');

    for (std::size_t offset = start;
         offset < buffer.size();)
    {
        const std::size_t rowCount = std::min<std::size_t>(16, buffer.size() - offset);

        // Buffer offset.
        out << std::setw(8)
            << offset
            << "  ";

        // Hexadecimal bytes.
        for (std::size_t column = 0; column < 16; ++column)
        {
            if (column < rowCount)
            {
                out << std::setw(2)
                    << static_cast<unsigned int>(
                        buffer[offset + column])
                    << ' ';
            }
            else
            {
                out << "   ";
            }
        }

        out << " |";

        // ASCII-compatible representation.
        for (std::size_t column = 0; column < rowCount; ++column)
        {
            const uint8_t value = buffer[offset + column];

            if (value >= 0x20 && value <= 0x7E)
                out << static_cast<char>(value);
            else
                out << '.';
        }

        out << "|\n";

        offset += rowCount;
    }

    std::cout << out.str();
}

std::string MLMonitorBackend::dumpSIDRegs(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("all") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDVoice1(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("voice1") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDVoice2(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("voice2") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDVoice3(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("voice3") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDVoices(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("voices") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDFilter(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("filter") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDPot(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpRegisters("pot") : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDAudio(uint8_t id) const
{
    if (!sidController)
        return "SID Controller not attached\n";

    return sidController->dumpSIDAudioStats(id);
}

std::string MLMonitorBackend::dumpSIDCutoffTable(uint8_t id) const
{
    auto* chip = getSID(id);
    return chip ? chip->dumpCutoffTable() : "SID not attached\n";
}

std::string MLMonitorBackend::dumpSIDList() const
{
    if (!sid)
        return "SID Manager not attached\n";

    std::ostringstream out;
    const auto configs = sid->getSIDConfigs();

    out << "INSTALLED SID CHIPS\n";
    out << "-------------------------------------------------------------\n";

    out << std::left
        << std::setw(4) << "ID"
        << std::setw(9) << "ADDRESS"
        << std::setw(9) << "MODEL"
        << std::setw(9) << "ENABLED"
        << std::setw(8) << "VOLUME"
        << std::setw(6) << "PAN"
        << "MUTED\n";

    out << "-------------------------------------------------------------\n";

    for (const auto& config : configs)
    {
        // Format the hexadecimal base address.
        std::ostringstream address;

        address << "$"
                << std::hex
                << std::uppercase
                << std::setw(4)
                << std::setfill('0')
                << config.baseAddress;

        // Format the volume percentage.
        const std::string volume =
            std::to_string(static_cast<int>(config.volume)) + "%";

        // Output the SID configuration.
        out << std::left
            << std::setw(4) << static_cast<int>(config.id)
            << std::setw(9) << address.str()
            << std::setw(9) << (config.model == SIDModel::MOS6581
                               ? "MOS6581" : "MOS8580")
            << std::setw(9) << (config.enabled ? "YES" : "NO")
            << std::setw(8) << volume
            << std::setw(6) << static_cast<int>(config.panning)
            << (config.muted ? "YES" : "NO")
            << "\n";
    }

    out << "-------------------------------------------------------------\n";
    out << "Total installed: " << configs.size() << " / 8\n";

    return out.str();
}

bool MLMonitorBackend::addSID(uint8_t id, uint16_t address, SIDModel model)
{
    if (!sidController)
        return false;

    SIDManager::SIDConfig config{};

    config.id = id;
    config.baseAddress = address;
    config.model = model;

    return sidController->addSID(config);
}

bool MLMonitorBackend::removeSID(uint8_t id)
{
    if (!sidController)
        return false;

    return sidController->removeSID(id);
}

bool MLMonitorBackend::setSIDEnabled(uint8_t id, bool enabled)
{
    if (!sidController)
        return false;

    return sidController->setSIDEnabled(id, enabled);
}

bool MLMonitorBackend::setSIDModel(uint8_t id, SIDModel model)
{
    if (!host)
        return false;

    return host->setSIDModel(id, model);
}

bool MLMonitorBackend::setSIDAddress(uint8_t id, uint16_t address)
{
    if (!sidController)
        return false;

    return sidController->setSIDAddress(id, address);
}

bool MLMonitorBackend::setSIDVolume(uint8_t id, uint8_t volume)
{
    if (!sidController)
        return false;

    return sidController->setSIDVolume(id, volume);
}

bool MLMonitorBackend::setSIDPanning(uint8_t id, int8_t panning)
{
    if (!sidController)
        return false;

    return sidController->setSIDPanning(id, panning);
}

bool MLMonitorBackend::setSIDMuted(uint8_t id, bool muted)
{
    if (!sidController)
        return false;

    return sidController->setSIDMuted(id, muted);
}

bool MLMonitorBackend::resetSIDAudioStats(uint8_t id)
{
    if (!sidController)
        return false;

    return sidController->resetSIDAudioStats(id);
}

void MLMonitorBackend::setPC(uint16_t value)
{
    if (!cpu)
        return;

    cpu->setPC(value);
    cpu->forceInstructionBoundaryForMonitor();
}

void MLMonitorBackend::cpuStepInstruction()
{
    if (!cpu || !host)
        return;

    int guard = 128;

    do
    {
        host->tickCycle();
    }
    while (!cpu->isAtInstructionBoundary() && --guard > 0);

    if (guard <= 0)
    {
        std::cerr
            << "MLMonitorBackend::cpuStepInstruction(): "
            << "CPU did not reach an instruction boundary.\n";
    }
}

std::string MLMonitorBackend::cpuAddressStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastAddressDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    auto modeName = [](CPU::CPUAddressDebugMode mode)
    {
        switch (mode)
        {
            case CPU::CPUAddressDebugMode::IndirectX:         return "($nn,X)";
            case CPU::CPUAddressDebugMode::IndirectY:         return "($nn),Y";
            case CPU::CPUAddressDebugMode::IndirectYBoundary: return "($nn),Y read";
            default:                                          return "None";
        }
    };

    std::ostringstream out;

    out << "Last Addressing Mode\n";
    out << "--------------------\n";

    if (!s.valid)
    {
        out << "No indirect addressing mode has been recorded yet.\n";
        return out.str();
    }

    out << "Mode:           " << modeName(s.mode) << "\n";
    out << "Operand PC:     $" << hexWord(s.operandPC) << "\n";
    out << "ZP operand:     $" << hexByte(s.zpOperand) << "\n";
    out << "Index value:    $" << hexByte(s.indexValue) << "\n";
    out << "Indexed ZP:     $" << hexByte(s.indexedZP) << "\n";
    out << "Pointer low:    $" << hexByte(s.pointerLowAddr)
        << " -> $" << hexByte(s.pointerLowValue) << "\n";
    out << "Pointer high:   $" << hexByte(s.pointerHighAddr)
        << " -> $" << hexByte(s.pointerHighValue) << "\n";
    out << "Base address:   $" << hexWord(s.baseAddress) << "\n";
    out << "Effective addr: $" << hexWord(s.effectiveAddress) << "\n";
    out << "Page crossed:   " << (s.pageCrossed ? "yes" : "no") << "\n";

    if (s.dummyReadUsed)
        out << "Dummy read:     $" << hexWord(s.dummyReadAddress) << "\n";
    else
        out << "Dummy read:     none\n";

    if (s.valueRead != 0 || s.mode == CPU::CPUAddressDebugMode::IndirectYBoundary)
        out << "Value read:     $" << hexByte(s.valueRead) << "\n";

    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuBranchStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastBranchDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last Branch\n";
    out << "-----------\n";

    if (!s.valid)
    {
        out << "No branch has been recorded yet.\n";
        return out.str();
    }

    out << "Opcode PC:      $" << hexWord(s.opcodePC) << "\n";
    out << "Opcode:         $" << hexByte(s.opcode) << "\n";
    out << "Mnemonic:       " << (s.mnemonic ? s.mnemonic : "") << "\n";
    out << "Condition:      " << (s.condition ? "true" : "false") << "\n";
    out << "Taken:          " << (s.taken ? "yes" : "no") << "\n";
    out << "Offset:         " << std::dec << int(s.offset) << "\n";
    out << "Operand PC:     $" << hexWord(s.operandPC) << "\n";
    out << "Old PC:         $" << hexWord(s.oldPC) << "\n";
    out << "New PC:         $" << hexWord(s.newPC) << "\n";
    out << "Page crossed:   " << (s.pageCrossed ? "yes" : "no") << "\n";

    if (s.taken)
        out << "Taken dummy:    $" << hexWord(s.takenDummyRead) << "\n";
    else
        out << "Taken dummy:    none\n";

    if (s.pageCrossed)
        out << "Page dummy:     $" << hexWord(s.pageCrossDummyRead) << "\n";
    else
        out << "Page dummy:     none\n";

    out << "Extra cycles:   " << std::dec << int(s.extraCycles) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuInterruptStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastInterruptEntryDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    auto typeName = [](CPU::InterruptEntryType type)
    {
        switch (type)
        {
            case CPU::InterruptEntryType::IRQ: return "IRQ";
            case CPU::InterruptEntryType::NMI: return "NMI";
            case CPU::InterruptEntryType::BRK: return "BRK";
            default: return "None";
        }
    };

    std::ostringstream out;

    out << "Last Interrupt Entry\n";
    out << "--------------------\n";
    out << "Type:          " << typeName(s.type) << "\n";

    if (s.type == CPU::InterruptEntryType::None)
    {
        out << "No interrupt entry has been recorded yet.\n";
        return out.str();
    }

    out << "Accepted PC:   $" << hexWord(s.acceptedAtPC) << "\n";
    out << "Pushed return: $" << hexWord(s.pushedReturnPC) << "\n";
    out << "Pushed SR:     $" << hexByte(s.pushedSR) << "\n";
    out << "Vector addr:   $" << hexWord(s.vectorAddress) << "\n";
    out << "Vector target: $" << hexWord(s.vectorTarget) << "\n";
    out << "Total cycles:  " << std::dec << s.totalCycles << "\n";

    out << "SP before:     $" << hexByte(s.spBefore) << "\n";
    out << "SP after:      $" << hexByte(s.spAfter) << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuIrqStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getIrqDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    auto flagsString = [](uint8_t sr)
    {
        std::string f;
        f += (sr & 0x80) ? 'N' : '.';
        f += (sr & 0x40) ? 'V' : '.';
        f += '-';
        f += (sr & 0x10) ? 'B' : '.';
        f += (sr & 0x08) ? 'D' : '.';
        f += (sr & 0x04) ? 'I' : '.';
        f += (sr & 0x02) ? 'Z' : '.';
        f += (sr & 0x01) ? 'C' : '.';
        return f;
    };

    std::ostringstream out;

    out << "CPU IRQ/NMI State\n";
    out << "-----------------\n";

    out << "PC:              $" << hexWord(s.pc) << "\n";
    out << "SR:              $" << hexByte(s.sr)
        << "  " << flagsString(s.sr) << "\n";

    out << "I flag:          " << (s.iFlag ? "set" : "clear") << "\n";
    out << "IRQ line:        " << (s.irqLineActive ? "active" : "inactive") << "\n";
    out << "NMI line:        " << (s.nmiLine ? "high" : "low") << "\n";
    out << "NMI pending:     " << (s.nmiPending ? "yes" : "no") << "\n";
    out << "IRQ suppress:    " << (s.irqSuppressOne ? "yes" : "no") << "\n";
    out << "RDY/BA line:     " << (s.rdyLine ? "high / released" : "low / CPU wait") << "\n";
    out << "AEC line:        " << (s.aecLine ? "high / CPU bus enabled" : "low / VIC owns bus") << "\n";
    out << "SO level:        " << (s.soLevel ? "high" : "low") << "\n";
    out << "Cycles left:     " << s.cyclesRemaining << "\n";
    out << "Total cycles:    " << s.totalCycles << "\n";

    out << "\nLast instruction:\n";
    out << "PC:              $" << hexWord(s.lastOpcodePC) << "\n";
    out << "Opcode:          $" << hexByte(s.lastOpcode) << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuCycleStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    const auto s = cpu->getCycleDebugState();

    std::ostringstream out;

    out << "CPU Cycle State\n";
    out << "---------------\n";

    out << "Total cycles:       " << s.totalCycles << "\n";
    out << "Cycles remaining:   " << s.cyclesRemaining << "\n";
    out << "Between instr:      " << (s.betweenInstructions ? "yes" : "no") << "\n";
    out << "RDY/BA line:        " << (s.rdyLine ? "high / released" : "low / CPU wait") << "\n";
    out << "AEC line:           " << (s.aecLine ? "high / CPU bus enabled" : "low / VIC owns bus") << "\n";
    out << "Halted/JAM:         " << (s.halted ? "yes" : "no") << "\n";

    out << "\nVideo timing:\n";
    out << "  Mode:             " << (s.mode == VideoMode::PAL ? "PAL" : "NTSC") << "\n";
    out << "  Frame cycles:     " << s.frameCycle << " / " << s.cyclesPerFrame << "\n";
    out << "  Raster/Dot:       " << s.raster << " / " << s.dot << "\n";

    out << "\nLast instruction:\n";
    out << "PC:                 $" << hexWord(s.lastOpcodePC) << "\n";
    out << "Opcode:             $" << hexByte(s.lastOpcode) << "\n";

    out << "\nBus cycle:\n";
    out << "  Active:           " << (s.busCycleActive ? "yes" : "no") << "\n";
    out << "  Type:             " << cpuBusCycleTypeName(s.busCycleType) << "\n";
    out << "  Address:          $" << hexWord(s.busAddress) << "\n";
    out << "  Value:            $" << hexByte(s.busValue) << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuJMPStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastJMPDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last JMP\n";
    out << "--------\n";

    if (!s.valid)
    {
        out << "No JMP has been recorded yet.\n";
        return out.str();
    }

    out << "JMP opcode PC:  $" << hexWord(s.jmpOpcodePC) << "\n";
    out << "Opcode:         $" << hexByte(s.opcode) << "\n";
    out << "Mode:           " << (s.indirect ? "indirect" : "absolute") << "\n";
    out << "Operand addr:   $" << hexWord(s.operandAddress) << "\n";

    if (s.indirect)
    {
        out << "Pointer addr:   $" << hexWord(s.pointerAddress) << "\n";
        out << "Low read addr:  $" << hexWord(s.lowReadAddress) << "\n";
        out << "High read addr: $" << hexWord(s.highReadAddress) << "\n";
        out << "Low/high bytes: $" << hexByte(s.lowByte)
            << " / $" << hexByte(s.highByte) << "\n";
        out << "Page bug:       " << (s.indirectPageBug ? "yes" : "no") << "\n";
    }
    else
    {
        out << "Target low/high:$" << hexByte(s.lowByte)
            << " / $" << hexByte(s.highByte) << "\n";
    }

    out << "Final PC:       $" << hexWord(s.finalPC) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuJSRStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastJSRDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last JSR Stack Push\n";
    out << "-------------------\n";

    if (!s.valid)
    {
        out << "No JSR has been recorded yet.\n";
        return out.str();
    }

    out << "JSR opcode PC:  $" << hexWord(s.jsrOpcodePC) << "\n";
    out << "Target PC:      $" << hexWord(s.targetPC) << "\n";
    out << "Pushed return:  $" << hexWord(s.pushedReturn) << "\n";
    out << "Pushed high/low:$" << hexByte(s.pushedHigh)
        << " / $" << hexByte(s.pushedLow) << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuPHAStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastPHADebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last PHA Stack Push\n";
    out << "-------------------\n";

    if (!s.valid)
    {
        out << "No PHA has been recorded yet.\n";
        return out.str();
    }

    out << "PHA opcode PC:  $" << hexWord(s.phaOpcodePC) << "\n";
    out << "Pushed A:       $" << hexByte(s.pushedA) << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuPHPStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastPHPDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last PHP Status Push\n";
    out << "--------------------\n";

    if (!s.valid)
    {
        out << "No PHP has been recorded yet.\n";
        return out.str();
    }

    out << "PHP opcode PC:  $" << hexWord(s.phpOpcodePC) << "\n";
    out << "Internal SR:    $" << hexByte(s.internalSR) << "\n";
    out << "Pushed SR:      $" << hexByte(s.pushedSR) << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuPLAStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastPLADebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last PLA Stack Pull\n";
    out << "-------------------\n";

    if (!s.valid)
    {
        out << "No PLA has been recorded yet.\n";
        return out.str();
    }

    out << "PLA opcode PC:  $" << hexWord(s.plaOpcodePC) << "\n";
    out << "Pulled A:       $" << hexByte(s.pulledA) << "\n";
    out << "Final A:        $" << hexByte(s.finalA) << "\n";
    out << "Z flag:         " << (s.zFlag ? "set" : "clear") << "\n";
    out << "N flag:         " << (s.nFlag ? "set" : "clear") << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuPLPStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastPLPDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last PLP Status Restore\n";
    out << "-----------------------\n";

    if (!s.valid)
    {
        out << "No PLP has been recorded yet.\n";
        return out.str();
    }

    out << "PLP opcode PC:  $" << hexWord(s.plpOpcodePC) << "\n";
    out << "Pulled SR:      $" << hexByte(s.pulledSR) << "\n";
    out << "Final SR:       $" << hexByte(s.finalSR) << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "I old/new:      " << (s.oldI ? "1" : "0")
        << " -> " << (s.newI ? "1" : "0") << "\n";
    out << "IRQ suppress:   " << (s.irqSuppressSet ? "set" : "not set") << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuRTIStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto rti = cpu->getLastRTIDebugState();
    const auto intr = cpu->getLastInterruptEntryDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last RTI Return\n";
    out << "---------------\n";

    if (!rti.valid)
    {
        out << "No RTI has been recorded yet.\n";

        if (intr.type != CPU::InterruptEntryType::None)
            out << "Compared to intr: no RTI recorded after last interrupt entry\n";

        return out.str();
    }

    out << "RTI opcode PC:  $" << hexWord(rti.rtiOpcodePC) << "\n";
    out << "Pulled SR:      $" << hexByte(rti.pulledSR) << "\n";
    out << "Final SR:       $" << hexByte(rti.finalSR) << "\n";
    out << "Pulled PCL/PCH: $" << hexByte(rti.pulledPCL)
        << " / $" << hexByte(rti.pulledPCH) << "\n";
    out << "Return PC:      $" << hexWord(rti.returnPC) << "\n";
    out << "SP before:      $" << hexByte(rti.spBefore) << "\n";
    out << "SP after:       $" << hexByte(rti.spAfter) << "\n";
    out << "I old/new:      " << (rti.oldI ? "1" : "0")
        << " -> " << (rti.newI ? "1" : "0") << "\n";
    out << "IRQ suppress:   " << (rti.irqSuppressSet ? "set" : "not set") << "\n";
    out << "Total cycles:   " << std::dec << rti.totalCycles << "\n";

    if (intr.type != CPU::InterruptEntryType::None)
    {
        out << "Compared to intr: ";

        if (rti.totalCycles < intr.totalCycles)
        {
            out << "STALE - RTI occurred before last interrupt entry\n";
        }
        else if (rti.totalCycles == intr.totalCycles)
        {
            out << "same cycle as last interrupt entry\n";
        }
        else
        {
            out << "fresh - RTI occurred after last interrupt entry\n";
        }
    }

    return out.str();
}

std::string MLMonitorBackend::cpuRTSStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getLastRTSDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last RTS Stack Pull\n";
    out << "-------------------\n";

    if (!s.valid)
    {
        out << "No RTS has been recorded yet.\n";
        return out.str();
    }

    out << "RTS opcode PC:  $" << hexWord(s.rtsOpcodePC) << "\n";
    out << "Pulled return:  $" << hexWord(s.pulledReturn) << "\n";
    out << "Final PC:       $" << hexWord(s.finalPC) << "\n";
    out << "Pulled low/high:$" << hexByte(s.pulledLow)
        << " / $" << hexByte(s.pulledHigh) << "\n";
    out << "SP before:      $" << hexByte(s.spBefore) << "\n";
    out << "SP after:       $" << hexByte(s.spAfter) << "\n";
    out << "Total cycles:   " << std::dec << s.totalCycles << "\n";

    return out.str();
}

std::string MLMonitorBackend::cpuStackStatus(int count) const
{
    if (!cpu)
        return "CPU not attached.\n";

    if (count <= 0)
        count = 16;

    if (count > 256)
        count = 256;

    const uint8_t sp = cpu->getSP();
    const uint8_t first = uint8_t(sp + 1);

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "CPU Stack\n";
    out << "---------\n";
    out << "SP:              $" << hexByte(sp) << "\n";
    out << "Next pop addr:   $" << hexWord(uint16_t(0x0100 | first)) << "\n";
    out << "Count:           " << std::dec << count << "\n\n";

    out << "Pop#  Addr   Value\n";

    for (int i = 0; i < count; ++i)
    {
        const uint8_t stackOffset = uint8_t(first + i);
        const uint16_t addr = uint16_t(0x0100 | stackOffset);
        const uint8_t value = cpu->debugRead(addr);

        out << std::dec << std::setw(4) << i << "  "
            << "$" << hexWord(addr) << "  "
            << "$" << hexByte(value) << "\n";
    }

    return out.str();
}

std::string MLMonitorBackend::cpuLastStatus() const
{
    if (!cpu)
        return "CPU not attached.\n";

    const auto s = cpu->getCycleDebugState();

    auto hexByte = [](uint8_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(2) << int(v);
        return os.str();
    };

    auto hexWord = [](uint16_t v)
    {
        std::ostringstream os;
        os << std::uppercase << std::hex << std::setfill('0')
           << std::setw(4) << int(v);
        return os.str();
    };

    std::ostringstream out;

    out << "Last CPU Instruction\n";
    out << "--------------------\n";
    out << "PC:          $" << hexWord(s.lastOpcodePC) << "\n";
    out << "Opcode:      $" << hexByte(s.lastOpcode) << "\n";
    out << "Cycles left: " << s.cyclesRemaining << "\n";
    out << "Raster/Dot:  " << s.raster << " / " << s.dot << "\n";

    return out.str();
}

void MLMonitorBackend::setJamMode(const std::string& mode)
{
    if (cpu)
    {
        if (mode == "freeze")
        {
            cpu->setJamMode(CPU::JamMode::FreezePC);
        }
        else if (mode == "halt")
        {
            cpu->setJamMode(CPU::JamMode::Halt);
        }
        else if (mode == "nop")
        {
            cpu->setJamMode(CPU::JamMode::NopCompat);
        }
    }
}

MLMonitorBackend::ResolvedDrive MLMonitorBackend::resolveDrive(int deviceNumber, DriveBusType busType) const
{
    ResolvedDrive result{};

    if (deviceNumber < 0 || deviceNumber > 255)
        return result;

    // --------------------------------------------------
    // Search the IEC bus.
    // --------------------------------------------------
    if ((busType == DriveBusType::Auto || busType == DriveBusType::IEC) && iecBus)
    {
        Peripheral* peripheral = iecBus->getDevice(deviceNumber);

        if (peripheral && peripheral->isDrive())
        {
            Drive* drive = peripheral->asDrive();

            if (drive)
            {
                result.drive = drive;
                result.busType = DriveBusType::IEC;
                result.deviceNumber = deviceNumber;
            }
        }
    }

    // --------------------------------------------------
    // Search the IEEE-488 bus.
    // --------------------------------------------------
    if ((busType == DriveBusType::Auto || busType == DriveBusType::IEEE488) && ieee488Bus)
    {
        const auto registeredDrives = ieee488Bus->getRegisteredDrives();

        for (const auto& entry : registeredDrives)
        {
            Drive* drive = entry.drive;

            if (!drive)
                continue;

            // Match the Commodore device number,
            // NOT the IEEE-488 participant ID.
            if (drive->getDeviceNumber() != deviceNumber)
                continue;

            if (result.drive && result.drive != drive)
                return {};

            result.drive = drive;
            result.busType = DriveBusType::IEEE488;
            result.deviceNumber = deviceNumber;

            break;
        }
    }

    return result;
}

void MLMonitorBackend::dumpDriveList()
{
    bool foundAny = false;

    std::cout << "Attached Disk Drives:\n";
    std::cout << "------------------------------------------------------------\n";

    auto printDrive = [&](const char* busName, int id, Drive* drive)
    {
        if (!drive)
            return;

        foundAny = true;

        const std::string image = drive->getLoadedDiskName();
        const std::string status = decodeDriveStatus(drive->getDriveStatus());

        std::cout << "\n";
        std::cout << "  Bus:         " << busName << "\n";
        std::cout << "  Device:      " << id << "\n";
        std::cout << "  Type:        " << drive->getDriveTypeName() << "\n";
        std::cout << "  Disk:        "
                  << (image.empty() ? "(none)" : image) << "\n";
        std::cout << "  Status:      " << status << "\n";
        std::cout << "  Track:       "
                  << static_cast<int>(drive->getCurrentTrack()) << "\n";
        std::cout << "  Sector:      "
                  << static_cast<int>(drive->getCurrentSector()) << "\n";
    };

    // ---------------------------------------------------
    // IEC drives
    // ---------------------------------------------------
    if (iecBus)
    {
        for (const auto& [id, peripheral] : iecBus->getRegisteredPeripherals())
        {
            if (!peripheral || !peripheral->isDrive())
                continue;

            printDrive("IEC", id, peripheral->asDrive());
        }
    }

    // ---------------------------------------------------
    // IEEE-488 drives
    // ---------------------------------------------------
    if (ieee488Bus)
    {
        for (const auto& entry : ieee488Bus->getRegisteredDrives())
        {
            Drive* drive = entry.drive;

            if (!drive)
                continue;

            // Use Commodore device number, not bus participant ID.
            printDrive("IEEE-488", drive->getDeviceNumber(), drive);

            // Print the internal IEEE-488 participant ID
            // for additional debugging.
            std::cout << "  Participant: " << entry.participantId << "\n";
        }
    }

    if (!foundAny)
        std::cout << "  No disk drives attached.\n";

    std::cout << "\n";
}

void MLMonitorBackend::dumpDriveSummary(int id, DriveBusType busType)
{
    // Resolve the drive using either IEC or IEEE-488.
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";

        return;
    }

    Drive* drive = resolved.drive;

    // Get Drive status
    std::string currentStatus = decodeDriveStatus(drive->getDriveStatus());

    std::stringstream oss;
    const char* busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";
    oss << "Drive " << id << " Summary:\n";
    oss << "  Bus:         " << busName << "\n";
    oss << "  Type:        " << drive->getDriveTypeName() << "\n";

    // Discover available floppy mechanisms.
    const auto hardware = drive->enumerateDriveHardware();

    std::vector<DriveHardwareInfo> mechanisms;

    for (const auto& component : hardware)
    {
        if (component.type == DriveHardwareType::Mechanism)
            mechanisms.push_back(component);
    }

    // Preserve existing summary formatting for single-mechanism drives.
    if (mechanisms.size() <= 1)
    {
        oss << "  Image:       "
            << drive->getLoadedDiskName() << "\n";

        oss << "  Disk Loaded: "
            << (drive->isDiskLoaded() ? "Yes" : "No")
            << "\n\n";

        oss << "  Track:       "
            << static_cast<int>(drive->getCurrentTrack())
            << "\n";

        oss << "  Sector:      "
            << static_cast<int>(drive->getCurrentSector())
            << "\n";

        oss << "  Motor:       "
            << (drive->isMotorOn() ? "On" : "Off")
            << "\n\n";
    }
    else
    {
        oss << "\n  Disk Mechanisms:\n";

        for (const auto& component : mechanisms)
        {
            DriveMechanismDebugView view;

            if (!drive->getHardwareMechanismDebug(component.id, view))
            {
                oss << "    " << component.name
                    << ": Information unavailable.\n";
                continue;
            }

            oss << "\n    " << component.name << ":\n";

            oss << "      Disk Loaded: "
                << (view.diskInserted ? "Yes" : "No")
                << "\n";

            if (view.diskInserted)
            {
                oss << "      Image:       "
                    << (view.diskPath.empty()
                            ? "(unknown)"
                            : view.diskPath)
                    << "\n";
            }

            oss << "      Track:       "
                << static_cast<unsigned>(view.track)
                << "\n";

            oss << "      Sector:      "
                << static_cast<unsigned>(view.sector)
                << "\n";

            oss << "      Motor:       "
                << (view.motorOn ? "On" : "Off")
                << "\n";
        }

        oss << "\n";
    }

    if (resolved.busType == DriveBusType::IEC)
    {
        // IEC serial bus signals.
        if (const auto* iecDevice = dynamic_cast<const IECDevice*>(drive))
        {
            oss << "  IEC Bus:\n";

            oss << "    ATN:       "
                << (iecDevice->getAtnLineLow() ? "Low" : "High") << "\n";

            oss << "    CLK:       "
                << (iecDevice->getClkLineLow() ? "Low" : "High") << "\n";

            oss << "    DATA:      "
                << (iecDevice->getDataLineLow() ? "Low" : "High") << "\n";

            oss << "    SRQ:       "
                << (iecDevice->getSRQAsserted() ? "Low" : "High") << "\n";
        }
        else
            oss << "  IEC device interface unavailable.\n";
    }
    else if (resolved.busType == DriveBusType::IEEE488)
    {
        // IEEE-488 parallel bus signals.
        if (ieee488Bus)
        {
            const auto s = ieee488Bus->snapshotPhysical();

            auto level = [](bool high)
            {
                return high ? "High" : "Low";
            };

            oss << "  IEEE-488 Bus:\n";

            oss << "    ATN:       " << level(s.atn) << "\n";
            oss << "    DAV:       " << level(s.dav) << "\n";
            oss << "    NRFD:      " << level(s.nrfd) << "\n";
            oss << "    NDAC:      " << level(s.ndac) << "\n";
            oss << "    EOI:       " << level(s.eoi) << "\n";
            oss << "    IFC:       " << level(s.ifc) << "\n";
            oss << "    REN:       " << level(s.ren) << "\n";
            oss << "    SRQ:       " << level(s.srq) << "\n";

            oss << "    DIO:       $"
                << hex2(s.dio) << "\n";
        }
        else
            oss << "  IEEE-488 bus not attached.\n";
    }

    oss << "\n";
    oss << "  Status:      " << currentStatus << "\n";
    std::cout << oss.str();
}

void MLMonitorBackend::dumpDriveChip(int id, uint32_t chipId, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    const auto hardware = drive->enumerateDriveHardware();

    const auto it = std::find_if(hardware.begin(), hardware.end(), [chipId](const DriveHardwareInfo& info)
    {
        return info.id == chipId;
    });

    if (it == hardware.end())
    {
        std::cout << "Drive " << id
                  << " has no hardware component with ID "
                  << chipId << ".\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    switch (it->type)
    {
        case DriveHardwareType::CIA6526:
        case DriveHardwareType::CIA8520:
        {
            const DriveCIABase* cia = drive->getHardwareCIA(chipId);

            if (!cia)
            {
                std::cout << "CIA hardware is unavailable.\n";
                return;
            }

            dumpDriveCIARegisters(cia, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);
            return;
        }

        case DriveHardwareType::FDC177X:
        {
            const DriveFDCBase* fdc = drive->getHardwareFDC(chipId);

            if (!fdc)
            {
                std::cout << "FDC hardware is unavailable.\n";
                return;
            }

            dumpDriveFDCRegisters(fdc, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);
            return;
        }

        case DriveHardwareType::Mechanism:
        {
            DriveMechanismDebugView view;

            if (!drive->getHardwareMechanismDebug(chipId, view))
            {
                std::cout << "Mechanism component "
                          << chipId
                          << " is unavailable.\n";
                return;
            }

            dumpDriveMechanism(view, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);

            return;
        }

        case DriveHardwareType::RIOT6532:
        {
            const MOS6532* riot = drive->getHardwareRIOT(chipId);

            if (!riot)
            {
                std::cout << "RIOT6532 hardware is unavailable.\n";
                return;
            }

            dumpDriveRIOTRegisters(riot, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);
            return;
        }

        case DriveHardwareType::RRIOT6530:
        {
            const MOS6530* rriot = drive->getHardwareRRIOT(chipId);

            if (!rriot)
            {
                std::cout << "RRIOT6530 hardware is unavailable.\n";
                return;
            }

            dumpDriveRRIOTRegisters(rriot, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);
            return;
        }

        case DriveHardwareType::VIA6522:
        {
            const DriveVIABase* via = drive->getHardwareVIA(chipId);

            if (!via)
            {
                std::cout << "VIA component "
                          << chipId
                          << " is unavailable.\n";
                return;
            }

            dumpDriveVIARegisters(via, "Drive " + std::to_string(id) + " (" + busName + ") " + it->name);
            return;
        }

        default:
        {
            std::cout << "Hardware component "
                      << chipId
                      << " (" << it->name << ")"
                      << " does not currently support "
                      << "chip register inspection.\n";
            return;
        }
    }
}

void MLMonitorBackend::dumpDriveCIA(int id)
{
    if (!iecBus)
    {
        std::cout << "No IEC bus attached.\n";
        return;
    }

    Peripheral* dev = iecBus->getDevice(id);

    if (!dev || !dev->isDrive())
    {
        std::cout << "Drive " << id
                  << " is unavailable.\n";
        return;
    }

    Drive* drive = dev->asDrive();

    DriveHardwareInfo hardware;

    // Drives may expose either CIA6526 or CIA8520.
    bool found = findDriveHardware(drive, DriveHardwareType::CIA6526, 0, hardware);

    if (!found)
        found = findDriveHardware(drive, DriveHardwareType::CIA8520, 0, hardware);

    if (!found)
    {
        std::cout << "Drive " << id
                  << " does not have CIA hardware.\n";
        return;
    }

    const DriveCIABase* cia = drive->getHardwareCIA(hardware.id);

    if (!cia)
    {
        std::cout << "Drive " << id
                  << " CIA hardware is unavailable.\n";
        return;
    }

    dumpDriveCIARegisters(cia, "Drive " + std::to_string(id) + " (IEC) CIA");
}

void MLMonitorBackend::dumpDriveCPU(int id, DriveBusType busType, uint32_t cpuId)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    // First attempt to access the CPU through DriveHardware.
    const CPU* driveCPU = drive->getHardwareCPU(cpuId);

    // Temporary backward compatibility for drives that have
    // not implemented the new hardware interface yet.
    if (!driveCPU && cpuId == 0)
    {
        const auto hardware = drive->enumerateDriveHardware();

        if (hardware.empty())
            driveCPU = drive->getDriveCPU();
    }

    if (!driveCPU)
    {
        std::cout << "Drive " << id
                  << " does not have CPU hardware ID "
                  << cpuId << ".\n";
        return;
    }

    // Get current cpu state
    CPUState st = driveCPU->getState();

    auto hex2 = [](uint32_t v){
        std::ostringstream s;
        s << std::uppercase << std::hex << std::setw(2)
          << std::setfill('0') << (v & 0xFF);
        return s.str();
    };
    auto hex4 = [](uint32_t v){
        std::ostringstream s;
        s << std::uppercase << std::hex << std::setw(4)
          << std::setfill('0') << (v & 0xFFFF);
        return s.str();
    };
    auto flagsBits = [&](uint8_t p){
        std::string b;
        b += (p & 0x80) ? '1' : '0'; // N
        b += (p & 0x40) ? '1' : '0'; // V
        b += '-';                    // (unused)
        b += (p & 0x10) ? '1' : '0'; // B
        b += (p & 0x08) ? '1' : '0'; // D
        b += (p & 0x04) ? '1' : '0'; // I
        b += (p & 0x02) ? '1' : '0'; // Z
        b += (p & 0x01) ? '1' : '0'; // C
        return b;
    };

    // NEW: read opcode at PC
    uint8_t op = cpu->debugRead(st.PC);

    std::ostringstream out;
    const char* busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";
    out << "Drive " << id << " (" << busName << ")" << " CPU [" << cpuId << "]:\n";
    out << "PC=$" << hex4(st.PC)
        << "  A=$" << hex2(st.A)
        << "  X=$" << hex2(st.X)
        << "  Y=$" << hex2(st.Y)
        << "  SP=$" << hex2(st.SP)
        << "  P=$"  << hex2(st.SR)
        << "  (NV-BDIZC=" << flagsBits(st.SR) << ")\n";
    out << "OP=$" << hex2(op) << "\n";

    std::cout << out.str();
}

void MLMonitorBackend::driveCPUStep(int id, DriveBusType busType, uint32_t cpuId, bool instructionStep)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;
    CPU* driveCPU = drive->getHardwareCPU(cpuId);

    // Backward compatibility for drives not yet migrated.
    if (!driveCPU && cpuId == 0)
    {
        const auto hardware = drive->enumerateDriveHardware();

        if (hardware.empty())
            driveCPU = drive->getDriveCPU();
    }

    if (!driveCPU)
    {
        std::cout << "Drive " << id
                  << " does not have CPU hardware ID "
                  << cpuId << ".\n";
        return;
    }

    DriveMemoryBase* mem = drive->getMemory();

    DriveCPUContext context;
    CPUBus* cpuBus = nullptr;

    // Use the selected CPU's memory bus.
    if (drive->getDriveCPUContext(cpuId, context))
        cpuBus = context.bus;
    else if (cpuId == 0 && drive->enumerateDriveHardware().empty())
    {
        // Backward compatibility for drives not yet migrated.
        cpuBus = drive->getDriveBus();
    }

    if (!cpuBus)
    {
        std::cout << "Drive " << id
                  << " CPU " << cpuId
                  << " memory bus is unavailable.\n";
        return;
    }

    uint16_t pc = driveCPU->getPC();

    // Disassemble through the selected CPU's bus.
    std::string disASM = Disassembler::disassembleAt(pc, *cpuBus);

    std::cout << disASM << std::endl;

    drive->clearBreakpointHit();

    // Let migrated drives control their own CPU stepping.
    if (instructionStep)
    {
        // Execute one complete instruction.
        const DriveStepResult result = drive->debugStepInstruction(cpuId);

        switch (result)
        {
            case DriveStepResult::Completed:
                break;

            case DriveStepResult::InvalidCPU:
                std::cout << "Drive " << id
                          << " does not have CPU hardware ID "
                          << cpuId << ".\n";
                return;

            case DriveStepResult::Stalled:
            {
                if (drive->isBreakpointHit())
                {
                    const uint32_t hitCPU = drive->getBreakpointHitCPU();
                    const uint16_t hitAddress = drive->getBreakpointHitAddress();

                    std::cout << "Drive " << id
                              << " (" << (resolved.busType == DriveBusType::IEC
                                             ? "IEC"
                                             : "IEEE-488")
                              << ") breakpoint hit:\n";

                    std::cout << "  CPU:     " << hitCPU << "\n";

                    std::cout << "  Address: $"
                              << std::uppercase
                              << std::hex
                              << std::setw(4)
                              << std::setfill('0')
                              << hitAddress
                              << std::dec
                              << std::setfill(' ')
                              << "\n";
                }
                else
                {
                    std::cout << "Drive " << id
                              << " CPU " << cpuId
                              << " did not complete an instruction "
                              << "within the cycle limit.\n";
                }

                return;

            }

            case DriveStepResult::Unsupported:
                std::cout << "Drive " << id
                          << " does not support instruction stepping "
                          << "for CPU " << cpuId << ".\n";
                return;
        }
    }
    else
    {
        // Execute one CPU cycle using the existing interface.
        if (!drive->debugStepCPU(cpuId))
        {
            // Temporary compatibility for drives not yet migrated.
            if (cpuId == 0 && drive->enumerateDriveHardware().empty())
            {
                driveCPU->tick();

                uint32_t cycles = driveCPU->getElapsedCycles();

                if (cycles == 0)
                    cycles = 1;

                mem->tick(cycles);
            }
            else
            {
                std::cout << "Drive " << id
                          << " cannot advance CPU hardware ID "
                          << cpuId << ".\n";
                return;
            }
        }
    }

    // Dump CPU registers
    auto st = driveCPU->getState();
    auto hex2 = [](uint32_t v)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << (v & 0xFF);
        return s.str();
    };

    auto hex4 = [](uint32_t v)
    {
        std::ostringstream s;
        s << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << (v & 0xFFFF);
        return s.str();
    };

    auto flagsBits = [&](uint8_t p)
    {
        std::string b;
        b += (p & 0x80) ? '1' : '0'; // N
        b += (p & 0x40) ? '1' : '0'; // V
        b += '-';                    // (unused)
        b += (p & 0x10) ? '1' : '0'; // B
        b += (p & 0x08) ? '1' : '0'; // D
        b += (p & 0x04) ? '1' : '0'; // I
        b += (p & 0x02) ? '1' : '0'; // Z
        b += (p & 0x01) ? '1' : '0'; // C
        return b;
    };

    std::ostringstream out;
    out << "PC=$" << hex4(st.PC)
         << "  A=$" << hex2(st.A)
         << "  X=$" << hex2(st.X)
         << "  Y=$" << hex2(st.Y)
         << "  SP=$" << hex2(st.SP)
         << "  P=$" << hex2(st.SR)
         << "  (NV-BDIZC=" << flagsBits(st.SR) << ")\n";

    std::cout << out.str();
}

void MLMonitorBackend::dumpDriveMemory(int id, uint16_t startAddress, uint16_t count, DriveBusType busType, uint32_t cpuId)
{
    const uint16_t DEFAULT_COUNT = 16;
    const uint16_t bytesToDump = count == 0 ? DEFAULT_COUNT : count;

    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive "
                  << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    const CPUBus* driveBus = nullptr;

    // Resolve the CPU-specific memory bus.
    DriveCPUContext context;

    if (drive->getDriveCPUContext(cpuId, context))
    {
        driveBus = context.bus;
    }
    else if (cpuId == 0 &&
             drive->enumerateDriveHardware().empty())
    {
        // Legacy compatibility for drives not yet migrated.
        driveBus = drive->getDriveBus();
    }

    if (!driveBus)
    {
        std::cout << "Drive " << id
                  << " CPU " << cpuId
                  << " memory bus is unavailable.\n";
        return;
    }

    const char* busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    std::stringstream oss;

    oss << "Drive " << id
        << " (" << busName << ")"
        << " CPU [" << cpuId << "]"
        << " Memory Dump ($"
        << hex4(startAddress)
        << " for " << bytesToDump
        << " bytes):\n";

    oss << std::uppercase
        << std::hex
        << std::setfill('0');

    uint16_t currentAddress = startAddress;
    uint32_t bytesRead = 0;

    while (bytesRead < bytesToDump)
    {
        oss << "$"
            << std::setw(4)
            << static_cast<unsigned>(currentAddress)
            << ": ";

        std::string ascii;

        for (int i = 0; i < 8; ++i)
        {
            if (bytesRead >= bytesToDump)
            {
                oss << "   ";
                continue;
            }

            const uint8_t value =
                driveBus->peek(currentAddress);

            oss << std::setw(2)
                << static_cast<unsigned>(value)
                << " ";

            if (value >= 0x20 && value <= 0x7E)
                ascii += static_cast<char>(value);
            else
                ascii += '.';

            ++currentAddress;
            ++bytesRead;
        }

        oss << " " << ascii << "\n";
    }

    std::cout << oss.str();
}

void MLMonitorBackend::dumpDriveState(int id, DriveBusType busType)
{
    // Resolve the selected drive.
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    auto HL = [](bool low)
    {
        return low ? "L" : "H";
    };

    auto yn = [](bool value)
    {
        return value ? "1" : "0";
    };

    auto yesno = [](bool value)
    {
        return value ? "yes" : "no";
    };

    // ==================================================
    // IEC DRIVE STATE
    // ==================================================
    if (resolved.busType == DriveBusType::IEC)
    {
        const auto* diagnostics = dynamic_cast<const IECDriveDiagnostics*>(drive);

        if (!diagnostics)
        {
            std::cout << "IEC diagnostics are not available for this drive.\n";
            return;
        }

        const IECDriveSnapshot s = diagnostics->snapshotIEC();

        auto busStateToStr = [](IECDriveBusState st)
        {
            switch (st)
            {
                case IECDriveBusState::IDLE:
                    return "IDLE";

                case IECDriveBusState::AWAITING_COMMAND:
                    return "AWAITING_COMMAND";

                case IECDriveBusState::LISTENING:
                    return "LISTENING";

                case IECDriveBusState::TALKING:
                    return "TALKING";

                default:
                    return "UNKNOWN";
            }
        };

        std::cout << "Drive #" << id
                  << " IEC monitor state:\n\n";

        // ----------------------------------------------
        // Physical IEC bus signals
        // ----------------------------------------------
        std::cout << "Drive IEC physical:\n";

        std::cout << "  Lines seen:        "
                  << "ATN="  << HL(s.atnLow)  << "  "
                  << "CLK="  << HL(s.clkLow)  << "  "
                  << "DATA=" << HL(s.dataLow) << "  "
                  << "SRQ="  << HL(s.srqLow)  << "\n";

        std::cout << "  Drive pulls low:   "
                  << "ATN="  << yesno(s.drvAssertAtn)  << "  "
                  << "CLK="  << yesno(s.drvAssertClk)  << "  "
                  << "DATA=" << yesno(s.drvAssertData) << "  "
                  << "SRQ="  << yesno(s.drvAssertSrq)  << "\n\n";

        // ----------------------------------------------
        // Legacy IEC protocol state
        // ----------------------------------------------
        std::cout << "Legacy/software IEC decode:\n";

        std::cout << "  Mode: "
                  << busStateToStr(s.busState)
                  << "   listen=" << yn(s.listening)
                  << " talk=" << yn(s.talking)
                  << "   SA=";

        if (s.secondaryAddress < 0)
        {
            std::cout << "(none)\n";
        }
        else
        {
            std::cout << "$"
                      << hex2(static_cast<uint8_t>(
                          s.secondaryAddress))
                      << "\n";
        }

        // ----------------------------------------------
        // IEC shifter
        // ----------------------------------------------
        std::cout << "  Shifter: shift=$"
                  << hex2(s.shiftReg)
                  << " bits=" << s.bitsProcessed
                  << "\n";

        return;
    }

    // ==================================================
    // IEEE-488 DRIVE STATE
    // ==================================================
    if (resolved.busType == DriveBusType::IEEE488)
    {
        if (!ieee488Bus)
        {
            std::cout << "IEEE-488 bus not attached.\n";
            return;
        }

        const auto busSnapshot = ieee488Bus->snapshotPhysical();

        // IEEE-488 uses true = high/released.
        auto level = [](bool high)
        {
            return high ? "H" : "L";
        };

        std::cout << "Drive #" << id
                  << " IEEE-488 monitor state:\n\n";

        // ----------------------------------------------
        // Device registration
        // ----------------------------------------------
        std::cout << "IEEE-488 device:\n";
        std::cout << "  Device number:    " << id << "\n";

        bool registered = false;

        for (const auto& entry :
             ieee488Bus->getRegisteredDrives())
        {
            if (entry.drive == drive)
            {
                std::cout << "  Participant ID:   "
                          << entry.participantId << "\n";

                registered = true;
                break;
            }
        }

        std::cout << "  Registered:       "
                  << yesno(registered) << "\n\n";

        // ----------------------------------------------
        // IEEE-488 physical bus signals
        // ----------------------------------------------
        std::cout << "IEEE-488 physical bus:\n";

        std::cout << "  Handshake:        "
                  << "DAV="  << level(busSnapshot.dav)  << "  "
                  << "NRFD=" << level(busSnapshot.nrfd) << "  "
                  << "NDAC=" << level(busSnapshot.ndac) << "\n";

        std::cout << "  Control:          "
                  << "ATN=" << level(busSnapshot.atn) << "  "
                  << "EOI=" << level(busSnapshot.eoi) << "  "
                  << "IFC=" << level(busSnapshot.ifc) << "\n";

        std::cout << "  Other:            "
                  << "REN=" << level(busSnapshot.ren) << "  "
                  << "SRQ=" << level(busSnapshot.srq) << "\n";

        std::cout << "  Data bus:         DIO=$"
                  << hex2(busSnapshot.dio) << "\n";

        std::cout << "  (H=released/high, L=asserted/low)\n\n";

        // ----------------------------------------------
        // Bus registration summary
        // ----------------------------------------------
        std::cout << "IEEE-488 participants:\n";

        std::cout << "  Controllers:      "
                  << busSnapshot.controllerCount << "\n";

        std::cout << "  Devices:          "
                  << busSnapshot.deviceCount << "\n";

        std::cout << "  Drives:           "
                  << busSnapshot.driveCount << "\n\n";

        // ----------------------------------------------
        // Pending electrical transitions
        // ----------------------------------------------
        std::cout << "IEEE-488 events:\n";

        std::cout << "  Pending transitions: "
                  << busSnapshot.pendingTransitionCount
                  << "\n";

        return;
    }

    std::cout << "Unsupported drive bus type.\n";
}

void MLMonitorBackend::dumpDriveVIA1(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    DriveHardwareInfo hardware;

    // Find the first VIA.
    if (!findDriveHardware(drive, DriveHardwareType::VIA6522, 0, hardware))
    {
        std::cout << "Drive " << id
                  << " does not have a VIA1 chip.\n";
        return;
    }

    const DriveVIABase* via = drive->getHardwareVIA(hardware.id);

    if (!via)
    {
        std::cout << "Drive " << id
                  << " VIA1 hardware is unavailable.\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    dumpDriveVIARegisters(via, "Drive " + std::to_string(id) + " (" + busName + ") VIA1");
}

void MLMonitorBackend::dumpDriveVIA2(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    DriveHardwareInfo hardware;

    // Find the second VIA.
    if (!findDriveHardware(drive, DriveHardwareType::VIA6522, 1, hardware))
    {
        std::cout << "Drive " << id
                  << " does not have a VIA2 chip.\n";
        return;
    }

    const DriveVIABase* via = drive->getHardwareVIA(hardware.id);

    if (!via)
    {
        std::cout << "Drive " << id
                  << " VIA2 hardware is unavailable.\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    dumpDriveVIARegisters(via, "Drive " + std::to_string(id) + " (" + busName + ") VIA2");
}

void MLMonitorBackend::driveExecutionHistory(int id, const std::string& option, DriveBusType busType, uint32_t cpuId)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout
            << "Unable to resolve drive "
            << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    CPU* driveCPU = drive->getHardwareCPU(cpuId);

    // Backward compatibility for older drives.
    if (!driveCPU && cpuId == 0)
    {
        if (drive->enumerateDriveHardware().empty())
            driveCPU = drive->getDriveCPU();
    }

    if (!driveCPU)
    {
        std::cout
            << "Drive " << id
            << " does not have CPU hardware ID "
            << cpuId << ".\n";
        return;
    }

    ExecutionHistory* history = driveCPU->getExecutionHistory();

    if (!history)
    {
        std::cout
            << "Execution history is not available "
            << "for this drive CPU.\n";
        return;
    }

    if (option == "on")
    {
        history->setEnabled(true);

        std::cout
            << "Drive execution history enabled.\n";
        return;
    }

    if (option == "off")
    {
        history->setEnabled(false);

        std::cout
            << "Drive execution history disabled.\n";
        return;
    }

    if (option == "clear")
    {
        history->clear();

        std::cout
            << "Drive execution history cleared.\n";
        return;
    }

    if (option == "status")
    {
        std::cout
            << "Drive execution history: "
            << (history->isEnabled()
                ? "enabled"
                : "disabled")
            << "\n";

        std::cout
            << "Entries: "
            << history->size()
            << " / "
            << history->capacity()
            << "\n";

        return;
    }

    std::size_t requestedCount = 20;

    if (!option.empty())
    {
        try
        {
            if (option.find_first_not_of("0123456789") != std::string::npos)
                throw std::invalid_argument("Invalid count");

            std::size_t parsed = 0;

            const unsigned long value = std::stoul(option, &parsed, 10);

            if (parsed != option.size() || value == 0)
                throw std::invalid_argument("Invalid count");

            requestedCount = static_cast<std::size_t>(value);
        }
        catch (const std::exception&)
        {
            std::cout
                << "Usage: drive <id> history "
                << "[count|on|off|clear|status]\n";
            return;
        }
    }

    if (history->empty())
    {
        std::cout
            << "Drive execution history is empty.\n";
        return;
    }

    const std::size_t available = history->size();
    const std::size_t count = std::min(requestedCount, available);
    const std::size_t first = available - count;

    std::ostringstream out;

    out << "Drive " << id
        << " CPU [" << cpuId << "]"
        << " Execution History\n\n";

    out << "PC    BYTES       A  X  Y  SP SR  "
        << "CYCLES\n";

    out << "----  ---------   -- -- -- -- --  "
        << "----------\n";

    for (std::size_t i = first;
         i < available;
         ++i)
    {
        const ExecutionHistoryEntry& entry = (*history)[i];

        out << std::uppercase
            << std::hex
            << std::setfill('0');

        out << std::setw(4)
            << static_cast<unsigned>(entry.pc)
            << "  ";

        out << std::setw(2)
            << static_cast<unsigned>(entry.opcode)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.operand1)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.operand2)
            << "   ";

        out << std::setw(2)
            << static_cast<unsigned>(entry.a)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.x)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.y)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.sp)
            << ' ';

        out << std::setw(2)
            << static_cast<unsigned>(entry.sr)
            << "  ";

        out << std::dec
            << std::setfill(' ')
            << std::setw(10)
            << entry.totalCycles
            << '\n';
    }

    std::cout << out.str();
}

void MLMonitorBackend::mountDriveMechanism(int id, uint32_t mechanismId, const std::string& path, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    if (path.empty())
    {
        std::cout << "Disk image path cannot be empty.\n";
        return;
    }

    if (!drive->mountDiskToMechanism(mechanismId, path))
    {
        std::cout << "Unable to mount disk image in drive "
                  << id << " mechanism " << mechanismId
                  << ".\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    std::cout << "Drive " << id
              << " (" << busName << ")"
              << " mechanism " << mechanismId
              << " mounted:\n"
              << "  " << path << "\n";
}

void MLMonitorBackend::unmountDriveMechanism(int id, uint32_t mechanismId, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    if (!drive->unmountDiskFromMechanism(mechanismId))
    {
        std::cout << "Unable to unmount disk from drive "
                  << id << " mechanism " << mechanismId
                  << ".\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    std::cout << "Drive " << id
              << " (" << busName << ")"
              << " mechanism " << mechanismId
              << " unmounted.\n";
}

void MLMonitorBackend::dumpDriveHardware(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    const Drive* drive = resolved.drive;

    const auto hardware = drive->enumerateDriveHardware();

    const char* busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    std::cout << "Drive " << id << " (" << busName << ") Hardware:\n";

    if (hardware.empty())
    {
        std::cout << "  No hardware components reported.\n";
        return;
    }

    for (const auto& component : hardware)
    {
        std::cout << "  [" << component.id << "] "
                  << component.name
                  << " ("
                  << driveHardwareTypeName(component.type)
                  << ")";

        if (component.processorId >= 0)
            std::cout << " CPU=" << component.processorId;

        if (component.memoryMapped)
        {
            std::cout << " Base=$" << hex4(component.baseAddress);
            std::cout << " Size=" << std::dec << component.addressSize;
        }

        std::cout << "\n";
    }
}

void MLMonitorBackend::dumpDriveFDC(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id << ".\n";
        return;
    }

    Drive* drive = resolved.drive;

    DriveHardwareInfo hardware;

    if (!findDriveHardware(drive, DriveHardwareType::FDC177X, 0, hardware))
    {
        std::cout << "Drive " << id
                  << " does not have an FDC.\n";
        return;
    }

    const DriveFDCBase* fdc = drive->getHardwareFDC(hardware.id);

    if (!fdc)
    {
        std::cout << "Drive " << id
                  << " FDC hardware is unavailable.\n";
        return;
    }

    const std::string busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    dumpDriveFDCRegisters(fdc, "Drive " + std::to_string(id) + " (" + busName + ") FDC");
}

void MLMonitorBackend::addDriveBreakpoint(int id, uint16_t address, DriveBusType busType, uint32_t cpuId)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    if (!drive->getHardwareCPU(cpuId))
    {
        std::cout << "Drive " << id
                  << " does not have CPU hardware ID "
                  << cpuId << ".\n";
        return;
    }

    drive->addBreakpoint(cpuId, address);

    std::cout << "Drive " << id
              << " CPU [" << cpuId << "]"
              << " breakpoint added at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << "\n";
}

void MLMonitorBackend::addDriveConditionalBreakpoint(int id, uint16_t address, Drive::DriveBreakpoint::Condition condition,
    uint8_t value, DriveBusType busType, uint32_t cpuId)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    if (!drive->getHardwareCPU(cpuId))
    {
        std::cout << "Drive " << id
                  << " does not have CPU hardware ID "
                  << cpuId << ".\n";
        return;
    }

    drive->addBreakpoint(cpuId, address, condition, value);

    std::cout << "Drive " << id
              << " CPU [" << cpuId << "]"
              << " conditional breakpoint added at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << " value=$"
              << std::setw(2) << std::setfill('0')
              << static_cast<unsigned>(value)
              << std::dec << "\n";
}

void MLMonitorBackend::removeDriveBreakpoint(int id, uint16_t address, DriveBusType busType, uint32_t cpuId)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    if (!drive->getHardwareCPU(cpuId))
    {
        std::cout << "Drive " << id
                  << " does not have CPU hardware ID "
                  << cpuId << ".\n";
        return;
    }

    drive->removeBreakpoint(cpuId, address);

    std::cout << "Drive " << id
              << " CPU [" << cpuId << "]"
              << " breakpoint removed at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << "\n";
}

void MLMonitorBackend::clearDriveBreakpoints(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->clearBreakpoints();
    drive->clearBreakpointHit();

    std::cout << "Drive " << id << " breakpoints cleared.\n";
}

void MLMonitorBackend::dumpDriveBreakpoints(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The device may not exist or its "
                  << "number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    const auto& breakpoints = drive->getBreakpoints();

    if (breakpoints.empty())
    {
        std::cout << "Drive " << id << " has no breakpoints.\n";
        return;
    }

    std::cout << "Drive " << id << " breakpoints:\n";

    for (const Drive::DriveBreakpoint& bp : breakpoints)
    {
        std::cout << "  CPU " << std::dec << bp.cpuId
                  << "  $"
                  << std::hex << std::uppercase
                  << std::setw(4) << std::setfill('0')
                  << bp.address;

        switch (bp.condition)
        {
            case Drive::DriveBreakpoint::Condition::None:
                break;

            case Drive::DriveBreakpoint::Condition::AEquals:
                std::cout << " if A == $"
                          << std::setw(2)
                          << static_cast<unsigned>(bp.value);
                break;

            case Drive::DriveBreakpoint::Condition::XEquals:
                std::cout << " if X == $"
                          << std::setw(2)
                          << static_cast<unsigned>(bp.value);
                break;

            case Drive::DriveBreakpoint::Condition::YEquals:
                std::cout << " if Y == $"
                          << std::setw(2)
                          << static_cast<unsigned>(bp.value);
                break;
        }

        std::cout << std::dec << "\n";
    }
}


void MLMonitorBackend::addDriveReadWatchpoint(int id, uint16_t address, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->addWatchpoint(Drive::DriveWatchpoint::Type::Read, address);

    std::cout << "Drive "
              << id
              << " ("
              << (resolved.busType == DriveBusType::IEC
                      ? "IEC" : "IEEE-488")
              << ") READ watchpoint added at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << std::setfill(' ')
              << "\n";
}

void MLMonitorBackend::addDriveWriteWatchpoint(int id, uint16_t address, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->addWatchpoint(Drive::DriveWatchpoint::Type::Write, address);

    std::cout << "Drive "
              << id
              << " ("
              << (resolved.busType == DriveBusType::IEC
                      ? "IEC" : "IEEE-488")
              << ") WRITE watchpoint added at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << std::setfill(' ')
              << "\n";
}

void MLMonitorBackend::removeDriveReadWatchpoint(int id, uint16_t address, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->removeWatchpoint(Drive::DriveWatchpoint::Type::Read, address);

    std::cout << "Drive " << id
              << " ("
              << (resolved.busType == DriveBusType::IEC
                      ? "IEC" : "IEEE-488")
              << ") READ watchpoint removed at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << std::setfill(' ')
              << "\n";
}

void MLMonitorBackend::removeDriveWriteWatchpoint(int id, uint16_t address, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->removeWatchpoint(Drive::DriveWatchpoint::Type::Write, address);

    std::cout << "Drive " << id
              << " ("
              << (resolved.busType == DriveBusType::IEC
                      ? "IEC" : "IEEE-488")
              << ") WRITE watchpoint removed at $"
              << std::hex << std::uppercase
              << std::setw(4) << std::setfill('0')
              << address
              << std::dec << std::setfill(' ')
              << "\n";
}

void MLMonitorBackend::clearDriveWatchpoints(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    drive->clearWatchpoints();

    std::cout << "Drive "
              << id
              << " ("
              << (resolved.busType == DriveBusType::IEC
                      ? "IEC" : "IEEE-488")
              << ") watchpoints cleared.\n";
}

void MLMonitorBackend::dumpDriveWatchpoints(int id, DriveBusType busType)
{
    const ResolvedDrive resolved = resolveDrive(id, busType);

    if (!resolved)
    {
        std::cout << "Unable to resolve drive " << id
                  << ". The drive may not exist, or its "
                  << "device number may be ambiguous.\n";
        return;
    }

    Drive* drive = resolved.drive;

    const auto& watchpoints = drive->getWatchpoints();

    const char* busName = resolved.busType == DriveBusType::IEC ? "IEC" : "IEEE-488";

    if (watchpoints.empty())
    {
        std::cout << "Drive " << id << " (" << busName << ") has no watchpoints.\n";
        return;
    }

    std::cout << "Drive " << id << " (" << busName << ") watchpoints:\n";

    for (const auto& wp : watchpoints)
    {
        std::cout
            << "  "
            << (wp.type == Drive::DriveWatchpoint::Type::Read
                    ? "READ "
                    : "WRITE")
            << " $"
            << std::hex << std::uppercase
            << std::setw(4) << std::setfill('0')
            << wp.address
            << std::dec << std::setfill(' ')
            << "\n";
    }
}

void MLMonitorBackend::setExecutionHistoryEnabled(bool enabled)
{
    if (executionHistory == nullptr)
        return;

    executionHistory->setEnabled(enabled);
}

void MLMonitorBackend::clearExecutionHistory()
{
    if (executionHistory == nullptr)
        return;

    executionHistory->clear();
}

std::size_t MLMonitorBackend::getExecutionHistorySize() const
{
    if (executionHistory == nullptr)
        return 0;

    return executionHistory->size();
}

std::size_t MLMonitorBackend::getExecutionHistoryCapacity() const
{
    if (executionHistory == nullptr)
        return 0;

    return executionHistory->capacity();
}

std::vector<ExecutionHistoryEntry> MLMonitorBackend::getExecutionHistory(std::size_t count) const
{
    std::vector<ExecutionHistoryEntry> result;

    if (executionHistory == nullptr ||
        executionHistory->empty() ||
        count == 0)
    {
        return result;
    }

    const std::size_t available =
        executionHistory->size();

    const std::size_t numberToReturn =
        std::min(count, available);

    result.reserve(numberToReturn);

    const std::size_t firstIndex =
        available - numberToReturn;

    for (std::size_t index = firstIndex;
         index < available;
         ++index)
    {
        result.push_back((*executionHistory)[index]);
    }

    return result;
}

std::string MLMonitorBackend::jamModeToString() const
{
    if (cpu)
    {
        CPU::JamMode mode = cpu->getJamMode();
        switch(mode)
        {
            case CPU::JamMode::FreezePC: return "FreezePC";
            case CPU::JamMode::Halt: return "Halt";
            case CPU::JamMode::NopCompat: return "NopCompat";
        }
    }

    // Default
        return "Unknown";
}

std::string MLMonitorBackend::decodeDriveStatus(Drive::DriveStatus status)
{
    switch(status)
    {
        case Drive::DriveStatus::IDLE:      return "IDLE";
        case Drive::DriveStatus::READY:     return "READY";
        case Drive::DriveStatus::READING:   return "READING";
        case Drive::DriveStatus::WRITING:   return "WRITING";
        case Drive::DriveStatus::SEEKING:   return "SEEKING";
        default: return "IDLE";
     }

     return "IDLE";
}

const Printer* MLMonitorBackend::resolvePrinter() const
{
    if (!iecBus)
        return nullptr;

    for (int device = 4; device <= 5; ++device)
    {
        Peripheral* peripheral = iecBus->getDevice(device);

        if (peripheral && peripheral->isPrinter())
            return peripheral->asPrinter();
    }

    return nullptr;
}
