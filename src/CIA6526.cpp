// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "CIA6526.h"
#include "CPU.h"
#include "DataBusLatch.h"
#include <iomanip>
#include <sstream>

CIA6526::CIA6526() :
    cpu(nullptr),
    dataBus(nullptr),
    traceMgr(nullptr),
    portA(0xFF),
    portB(0xFF),
    ddrA(0x00),
    ddrB(0x00),
    timerA(0),
    timerASnap(0),
    timerALatched(false),
    timerB(0),
    timerBSnap(0),
    timerBLatched(false),
    timerALowByte(0),
    timerAHighByte(0),
    timerBLowByte(0),
    timerBHighByte(0),
    timerAControl(0),
    timerBControl(0),
    interruptStatus(0),
    interruptEnable(0),
    serialDataRegister(0),
    todTicks(0),
    todLatched(false),
    todAlarmSetMode(false),
    todAlarmTriggered(false),
    todStopped(true),
    cntLevel(true),
    lastCNT(true),
    spLevel(true),
    shiftReg(0),
    shiftCount(0)
{
    setMode(VideoMode::NTSC);
}

CIA6526::~CIA6526() = default;

void CIA6526::reset()
{
    portA               = 0xFF;
    portB               = 0xFF;
    ddrA                = 0x00;
    ddrB                = 0x00;

    timerA              = 0;
    timerASnap          = 0;
    timerALatched       = false;

    timerB              = 0;
    timerBSnap          = 0;
    timerBLatched       = false;

    timerALowByte       = 0;
    timerAHighByte      = 0;
    timerBLowByte       = 0;
    timerBHighByte      = 0;

    timerAControl       = 0;
    timerBControl       = 0;

    interruptStatus     = 0;
    interruptEnable     = 0;

    serialDataRegister  = 0;

    todClock[0]         = 0;
    todClock[1]         = 0;
    todClock[2]         = 0;
    todClock[3]         = 0;

    todAlarm[0]         = 0;
    todAlarm[1]         = 0;
    todAlarm[2]         = 0;
    todAlarm[3]         = 0;

    todLatch[0]         = 0;
    todLatch[1]         = 0;
    todLatch[2]         = 0;
    todLatch[3]         = 0;

    todTicks            = 0;

    todLatched          = false;
    todAlarmSetMode     = false;
    todAlarmTriggered   = false;
    todStopped          = true;

    cntLevel            = true;
    lastCNT             = true;
    spLevel             = true;

    shiftReg            = 0;
    shiftCount          = 0;

    // Recalculate TOD timing using the reset CRA value.
    updateTODThreshold();
}

void CIA6526::setMode(VideoMode mode)
{
    mode_ = mode;
    updateTODThreshold();
}

void CIA6526::setCNTLine(bool level)
{
    const bool rising = !cntLevel && level;

    if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_CNT))
    {
        std::ostringstream out;

        out << "[" << getCIAName() << ":CNT] level="
            << (level ? "H" : "L")
            << " rising="
            << (rising ? "Y" : "N");

        traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
    }

    lastCNT = cntLevel;
    cntLevel = level;

    if (!rising)
        return;

    // Receive serial data on CNT rising edges.
    shiftSerialInput();

    // Preserve external timer clock processing.
    cntChangedA();
    cntChangedB();
}

void CIA6526::setSPLine(bool level)
{
    spLevel = level;
}

void CIA6526::updateTimers(uint32_t cyclesElapsed)
{
    // Update hardware timers independently of TOD.
    updateTimerA(cyclesElapsed);
    updateTimerB(cyclesElapsed);

    // Advance TOD only when the clock is running.
    if (!todStopped)
    {
        todTicks += cyclesElapsed;

        while (todTicks >= todIncrementThreshold)
        {
            incrementTODClock(todTicks, todClock, todIncrementThreshold);
            checkTODAlarm(todClock, todAlarm, todAlarmTriggered, interruptStatus, interruptEnable);
        }
    }

    // Run chip-specific processing.
    postTimerUpdates(cyclesElapsed);

    // Reflect shared IRQ line.
    updateIRQLine();
}

uint8_t CIA6526::readRegister(uint16_t address)
{
    const uint8_t reg = static_cast<uint8_t>(address & 0x0F);
    uint8_t result = 0xFF;

    switch (reg)
    {
        case 0x00:
        {
            result = readPortA();
            break;
        }

        case 0x01:
        {
            result = readPortB();
            break;
        }

        case 0x02:
        {
            result = ddrA;
            break;
        }

        case 0x03:
        {
            result = ddrB;
            break;
        }

        case 0x04:
        {
            result = static_cast<uint8_t>(timerA & 0xFF);
            break;
        }

        case 0x05:
        {
            result = static_cast<uint8_t>((timerA >> 8) & 0xFF);
            break;
        }

        case 0x06:
        {
            result = static_cast<uint8_t>(timerB & 0xFF);
            break;
        }

        case 0x07:
        {
            result = static_cast<uint8_t>((timerB >> 8) & 0xFF);
            break;
        }

        case 0x08:
        {
            // Reading tenths releases the TOD read latch.
            result = binaryToBCD(todLatched ? todLatch[0] : todClock[0]);

            todLatched = false;
            break;
        }

        case 0x09:
        {
            // Reading seconds does not change latch state.
            result = binaryToBCD(todLatched ? todLatch[1] : todClock[1]);
            break;
        }

        case 0x0A:
        {
            // Reading minutes does not change latch state.
            result = binaryToBCD(todLatched ? todLatch[2] : todClock[2]);
            break;
        }

        case 0x0B:
        {
            // Reading hours latches the entire TOD clock.
            if (!todLatched)
                latchTODClock();

            result = encodeTODHour(todLatch[3]);

            break;
        }

        case 0x0C:
        {
            result = serialDataRegister;
            break;
        }

        case 0x0D:
        {
            // Bits 0-4 are interrupt sources; bit 7 is the
            // latched interrupt request.
            result = interruptStatus & 0x9F;

            // Reading ICR acknowledges all pending interrupt state,
            // including the latched master bit.
            interruptStatus = 0;

            updateIRQLine();
            break;
        }

        case 0x0E:
        {
            result = timerAControl & 0xEF;
            break;
        }

        case 0x0F:
        {
            result = static_cast<uint8_t>((timerBControl & 0x6F) | (todAlarmSetMode ? 0x80 : 0x00));
            break;
        }

        default:
        {
            result = 0xFF;
            break;
        }
    }

    return driveDataBus(result);
}

uint8_t CIA6526::peekRegister(uint16_t address)
{
    const uint8_t reg = static_cast<uint8_t>(address & 0x0F);

    switch (reg)
    {
        case 0x00:
            return readPortA();

        case 0x01:
            return readPortB();

        case 0x02:
            return ddrA;

        case 0x03:
            return ddrB;

        case 0x04:
            return static_cast<uint8_t>(timerA & 0xFF);

        case 0x05:
            return static_cast<uint8_t>((timerA >> 8) & 0xFF);

        case 0x06:
            return static_cast<uint8_t>(timerB & 0xFF);

        case 0x07:
            return static_cast<uint8_t>((timerB >> 8) & 0xFF);

        case 0x08:
            return binaryToBCD(todLatched ? todLatch[0] : todClock[0]);

        case 0x09:
            return binaryToBCD(todLatched ? todLatch[1] : todClock[1]);

        case 0x0A:
            return binaryToBCD(todLatched ? todLatch[2] : todClock[2]);

        case 0x0B:
            return encodeTODHour(todLatched ? todLatch[3] : todClock[3]);

        case 0x0C:
            return serialDataRegister;

        case 0x0D:
            return static_cast<uint8_t>(interruptStatus & 0x9F);

        case 0x0E:
            return static_cast<uint8_t>(timerAControl & 0xEF);

        case 0x0F:
            return static_cast<uint8_t>((timerBControl & 0x6F) | (todAlarmSetMode ? 0x80 : 0x00));

        default:
            return 0xFF;
    }
}

void CIA6526::writeRegister(uint16_t address, uint8_t value)
{
    uint8_t reg = address & 0x0F;

    switch(reg)
    {
        case 0x00:
        {
            portA = value;
            portAOutputChanged(getPortAOutput());
            break;
        }
        case 0x01:
        {
            portB = value;
            portBOutputChanged(getPortBOutput());
            break;
        }
        case 0x02:
        {
            ddrA = value;
            portAOutputChanged(getPortAOutput());
            break;
        }
        case 0x03:
        {
            ddrB = value;
            portBOutputChanged(getPortBOutput());
            break;
        }
        case 0x04:
        {
            timerALowByte = value;

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;
                out << "[" << getCIAName() << ":TIMER] TA latch low write=$"
                    << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                    << " latch=$"
                    << std::setw(4) << int((uint16_t(timerAHighByte) << 8) | timerALowByte);

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            break;
        }
        case 0x05:
        {
            timerAHighByte = value;

            // Writing the high byte while Timer A is stopped
            // transfers the complete latch into the counter.
            if ((timerAControl & 0x01) == 0)
                timerA = static_cast<uint16_t>((static_cast<uint16_t>(timerAHighByte) << 8) | timerALowByte);

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;

                out << "[" << getCIAName()
                    << ":TIMER] TA latch high write=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << int(value)
                    << " latch=$"
                    << std::setw(4)
                    << int((uint16_t(timerAHighByte) << 8) |
                           timerALowByte);

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            break;
        }
        case 0x06:
        {
            timerBLowByte = value;

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;
                out << "[" << getCIAName() << ":TIMER] TB latch low write=$"
                    << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                    << " latch=$"
                    << std::setw(4) << int((uint16_t(timerBHighByte) << 8) | timerBLowByte);
                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }
            break;
        }
        case 0x07:
        {
            timerBHighByte = value;

            // Writing the high byte while Timer B is stopped
            // transfers the complete latch into the counter.
            if ((timerBControl & 0x01) == 0)
                timerB = static_cast<uint16_t>((static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte);

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;

                out << "[" << getCIAName()
                    << ":TIMER] TB latch high write=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << int(value)
                    << " latch=$"
                    << std::setw(4)
                    << int((uint16_t(timerBHighByte) << 8) |
                           timerBLowByte);

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            break;
        }
        case 0x08:
        {
            if (todAlarmSetMode) // Writing to alarm
            {
                todAlarm[0] = bcdToBinary(value & 0x0F);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] alarm 1/10 write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " alarm="
                        << std::dec << int(todAlarm[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todAlarm[2]) << ":"
                        << std::setw(2) << int(todAlarm[1]) << "."
                        << int(todAlarm[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            else // Writing to clock
            {
                todClock[0] = bcdToBinary(value & 0x0F);

                // Writing tenths restarts a stopped TOD clock.
                if (todStopped)
                {
                    todTicks = 0;
                    todStopped = false;
                }

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] clock 1/10 write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " clock="
                        << std::dec << int(todClock[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todClock[2]) << ":"
                        << std::setw(2) << int(todClock[1]) << "."
                        << int(todClock[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            break;
        }
        case 0x09:
        {
            if (todAlarmSetMode)
            {
                todAlarm[1] = bcdToBinary(value & 0x7F);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] alarm seconds write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " alarm="
                        << std::dec << int(todAlarm[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todAlarm[2]) << ":"
                        << std::setw(2) << int(todAlarm[1]) << "."
                        << int(todAlarm[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            else
            {
                todClock[1] = bcdToBinary(value & 0x7F);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] clock seconds write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " clock="
                        << std::dec << int(todClock[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todClock[2]) << ":"
                        << std::setw(2) << int(todClock[1]) << "."
                        << int(todClock[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            break;
        }
        case 0x0A:
        {
            if (todAlarmSetMode)
            {
                todAlarm[2] = bcdToBinary(value & 0x7F);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] alarm minutes write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " alarm="
                        << std::dec << int(todAlarm[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todAlarm[2]) << ":"
                        << std::setw(2) << int(todAlarm[1]) << "."
                        << int(todAlarm[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            else
            {
                todClock[2] = bcdToBinary(value & 0x7F);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] clock minutes write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " clock="
                        << std::dec << int(todClock[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todClock[2]) << ":"
                        << std::setw(2) << int(todClock[1]) << "."
                        << int(todClock[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            break;
        }
        case 0x0B:
        {
            if (todAlarmSetMode)
            {
                todAlarm[3] = decodeTODHour(value);

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] alarm hours write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " alarm="
                        << std::dec << int(todAlarm[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todAlarm[2]) << ":"
                        << std::setw(2) << int(todAlarm[1]) << "."
                        << int(todAlarm[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            else
            {
                // The 6526 toggles AM/PM when writing hour 12
                // to the clock, but not when writing the alarm.
                uint8_t hourValue = value & 0x9F;

                if ((hourValue & 0x1F) == 0x12)
                    hourValue ^= 0x80;

                todClock[3] = decodeTODHour(hourValue);

                // Writing hours stops TOD until tenths is written.
                todStopped = true;
                todTicks = 0;

                if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
                {
                    std::ostringstream out;
                    out << "[" << getCIAName() << ":TOD] clock hours write raw=$"
                        << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << int(value)
                        << " clock="
                        << std::dec << int(todClock[3]) << ":"
                        << std::setw(2) << std::setfill('0') << int(todClock[2]) << ":"
                        << std::setw(2) << int(todClock[1]) << "."
                        << int(todClock[0]);
                    traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
                }
            }
            break;
        }
        case 0x0C:
            serialDataRegister = value;
            break;
        case 0x0D:
        {
            const uint8_t mask = value & 0x1F;

            if (value & 0x80)
            {
                interruptEnable |= mask;

                // Enabling an already-pending interrupt source
                // must latch the master interrupt request.
                if (interruptStatus & interruptEnable & 0x1F)
                    interruptStatus |= 0x80;
            }
            else
            {
                // Disabling a source does not acknowledge
                // an already-latched interrupt request.
                interruptEnable &= static_cast<uint8_t>(~mask);
            }

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_IRQ))
            {
                std::ostringstream out;

                out << "[" << getCIAName()
                    << ":IRQ] IER write value=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << int(value)
                    << " newIER=$"
                    << std::setw(2)
                    << int(interruptEnable & 0x1F);

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            updateIRQLine();
            break;
        }
        case 0x0E:
        {
            const uint8_t cra = value;

            // Reset partial serial transfers when switching
            // between input and output modes.
            if ((timerAControl ^ cra) & 0x40)
            {
                shiftReg = 0;
                shiftCount = 0;
            }

            // Bit 4 = FORCE LOAD strobe.
            if (cra & 0x10)
                timerA = static_cast<uint16_t>((static_cast<uint16_t>(timerAHighByte) << 8) | timerALowByte);

            // Store control register with FORCE LOAD cleared.
            // START resumes the existing counter without reloading.
            timerAControl = static_cast<uint8_t>(cra & ~0x10);

            // CRA bit 7 controls the TOD frequency divider.
            updateTODThreshold();

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;

                out << "[" << getCIAName() << ":TIMER] CRA write=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0') << int(value)
                    << " latched=$" << std::setw(2) << int(timerAControl)
                    << " timerA=$" << std::setw(4) << timerA;

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            break;
        }
        case 0x0F:
        {
            todAlarmSetMode = (value & 0x80) != 0;

            const uint8_t crb = value & 0x7F;

            // Bit 4 = FORCE LOAD strobe.
            if (crb & 0x10)
                timerB = static_cast<uint16_t>((static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte);

            // Store control register with FORCE LOAD cleared.
            // START resumes the existing counter without reloading.
            timerBControl = static_cast<uint8_t>(crb & ~0x10);

            if (traceMgr && traceMgr->ciaDetailOn(getCIANumber(), TraceManager::TraceDetail::CIA_TIMER))
            {
                std::ostringstream out;

                out << "[" << getCIAName() << ":TIMER] CRB write=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0') << int(value)
                    << " latched=$" << std::setw(2) << int(timerBControl)
                    << " timerB=$" << std::setw(4) << timerB;

                traceMgr->recordCustomEvent(out.str(), makeCIAStamp());
            }

            break;
        }
        default:
            break;
    }

    // Reevaluate the alarm after TOD clock or alarm writes.
    if (reg >= 0x08 && reg <= 0x0B)
        checkTODAlarm(todClock, todAlarm, todAlarmTriggered, interruptStatus, interruptEnable);
}

CIA6526::TimerBClockSource CIA6526::getTimerBClockSource() const
{
    switch (timerBControl & 0x60)
    {
        case 0x00: return TimerBClockSource::Phi2;
        case 0x20: return TimerBClockSource::CNT;
        case 0x40: return TimerBClockSource::TimerA;
        case 0x60: return TimerBClockSource::TimerAWithCNT;
    }

    return TimerBClockSource::Phi2;
}

void CIA6526::updateTimerA(uint32_t cyclesElapsed)
{
    if (!(timerAControl & 0x01) || cyclesElapsed == 0)
        return;

    const bool taCntMode = (timerAControl & 0x20) != 0;

    if (taCntMode)
        return;

    while (cyclesElapsed > 0)
    {
        uint32_t cur = (timerA == 0) ? 0x10000u : timerA;

        if (cyclesElapsed < cur)
        {
            timerA = static_cast<uint16_t>(cur - cyclesElapsed);
            break;
        }

        // Consume cycles until underflow.
        cyclesElapsed -= cur;
        timerA = 0;

        triggerInterrupt(INTERRUPT_TIMER_A);

        if (traceMgr && traceMgr->isEnabled())
            traceMgr->recordCiaTimer(getCIANumber(), 'A', timerA, true, makeCIAStamp());

        // Reload the counter in both operating modes.
        timerA = static_cast<uint16_t>((static_cast<uint16_t>(timerAHighByte) << 8) | timerALowByte);

        const bool oneShot = (timerAControl & 0x08) != 0;

        // Cascade Timer B on every Timer A underflow,
        // including the final underflow in one-shot mode.
        if (timerBControl & 0x40)
            handleTimerBCascade();

        // Preserve existing serial shift behavior.
        if (timerAControl & 0x40)
        {
            const uint8_t bit = cntLevel ? 1u : 0u;

            shiftReg = static_cast<uint8_t>((shiftReg << 1) | (bit & 1));

            if (++shiftCount == 8)
            {
                serialDataRegister = shiftReg;
                shiftCount = 0;

                triggerInterrupt(INTERRUPT_SERIAL_SHIFT_REGISTER);
            }
        }

        // One-shot stops after reload and underflow processing.
        if (oneShot)
        {
            timerAControl &= static_cast<uint8_t>(~0x01);
            break;
        }
    }
}

void CIA6526::updateTimerB(uint32_t cyclesElapsed)
{
    const bool tbStarted = (timerBControl & 0x01) != 0;
    const bool tbCNT     = (timerBControl & 0x20) != 0;
    const bool tbCascade = (timerBControl & 0x40) != 0;

    if (!tbStarted || tbCNT || tbCascade || cyclesElapsed == 0)
        return;

    while (cyclesElapsed > 0)
    {
        uint32_t cur = (timerB == 0) ? 0x10000u : timerB;

        if (cyclesElapsed < cur)
        {
            timerB = static_cast<uint16_t>(cur - cyclesElapsed);
            break;
        }

        // Consume cycles until underflow.
        cyclesElapsed -= cur;
        timerB = 0;

        triggerInterrupt(INTERRUPT_TIMER_B);

        if (traceMgr && traceMgr->isEnabled())
            traceMgr->recordCiaTimer(getCIANumber(), 'B', timerB, true, makeCIAStamp());

        // Reload in both continuous and one-shot modes.
        timerB = static_cast<uint16_t>((static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte);

        // One-shot mode stops after reloading.
        if (timerBControl & 0x08)
        {
            timerBControl &= static_cast<uint8_t>(~0x01);
            break;
        }
    }
}

void CIA6526::handleTimerBCascade()
{
    // Timer B must be started and configured
    // to count Timer A underflows.
    if (!(timerBControl & 0x40) || !(timerBControl & 0x01))
        return;

    // CRB bits 5 and 6 both set:
    // Count Timer A underflows only while CNT is high.
    if (getTimerBClockSource() == TimerBClockSource::TimerAWithCNT)
    {
        if (!cntLevel)
            return;
    }

    // Consume one Timer B tick.
    uint32_t current = timerB ? timerB : 0x10000u;

    if (current > 1)
        timerB = static_cast<uint16_t>(current - 1);
    else
    {
        // Timer B underflow.
        triggerInterrupt(INTERRUPT_TIMER_B);

        if (traceMgr && traceMgr->isEnabled())
            traceMgr->recordCiaTimer(getCIANumber(), 'B', timerB, true, makeCIAStamp());

        // Reload the counter in both operating modes.
        timerB = static_cast<uint16_t>((static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte);

        // Stop after underflow in one-shot mode.
        if (timerBControl & 0x08)
            timerBControl &= static_cast<uint8_t>(~0x01);
    }
}

void CIA6526::latchTODClock()
{
    todLatch[0] = todClock[0];
    todLatch[1] = todClock[1];
    todLatch[2] = todClock[2];
    todLatch[3] = todClock[3];
    todLatched = true;
}

void CIA6526::incrementTODClock(uint32_t& todTicks, uint8_t todClock[], uint32_t todIncrementThreshold)
{
    todTicks -= todIncrementThreshold;

    // Increment TOD clock
    todClock[0]++; // Increment 1/10 seconds
    if (todClock[0] >= 10)
    {
        todClock[0] = 0;
        todClock[1]++; // Increment seconds
        if (todClock[1] >= 60)
        {
            todClock[1] = 0;
            todClock[2]++; // Increment minutes
            if (todClock[2] >= 60)
            {
                todClock[2] = 0;
                todClock[3]++; // Increment hours
                if (todClock[3] >= 24)
                {
                    todClock[3] = 0; // Wrap around hours
                }
            }
        }
    }
}

void CIA6526::checkTODAlarm(uint8_t todClock[], const uint8_t todAlarm[], bool& todAlarmTriggered, uint8_t& interruptStatus,
                             uint8_t interruptEnable)
{
    const bool matches =
        todClock[0] == todAlarm[0] &&
        todClock[1] == todAlarm[1] &&
        todClock[2] == todAlarm[2] &&
        todClock[3] == todAlarm[3];

    // Trigger only when entering a matching state.
    if (matches && !todAlarmTriggered)
    {
        todAlarmTriggered = true;
        triggerInterrupt(INTERRUPT_TOD_ALARM);
    }
    else if (!matches)
    {
        // Rearm once the clock no longer matches.
        todAlarmTriggered = false;
    }
}

uint8_t CIA6526::encodeTODHour(uint8_t hour)
{
    hour %= 24;

    const bool pm = hour >= 12;

    uint8_t hour12 = hour % 12;

    if (hour12 == 0)
        hour12 = 12;

    return static_cast<uint8_t>(binaryToBCD(hour12) | (pm ? 0x80 : 0x00));
}

uint8_t CIA6526::decodeTODHour(uint8_t value)
{
    const bool pm = (value & 0x80) != 0;

    uint8_t hour = bcdToBinary(value & 0x1F);

    hour %= 12;

    if (pm)
        hour += 12;

    return hour;
}

void CIA6526::updateTODThreshold()
{
    const uint32_t cpuFrequency = (mode_ == VideoMode::NTSC) ? 1022727u : 985248u;
    const uint32_t inputFrequency = (mode_ == VideoMode::NTSC) ? 60u : 50u;

    // CRA bit 7 selects the TOD input divider.
    const uint32_t divider = (timerAControl & 0x80) ? 5u : 6u;

    // Convert the selected TOD divider into CPU cycles.
    todIncrementThreshold = (cpuFrequency * divider + inputFrequency / 2u) / inputFrequency;
}

void CIA6526::cntChangedA()
{
    const bool taStarted = (timerAControl & 0x01) != 0;
    const bool taCNT     = (timerAControl & 0x20) != 0;

    // Timer A counts CNT rising edges only when CRA bit5 selects CNT.
    if (!taStarted || !taCNT)
        return;

    uint32_t current = timerA ? timerA : 0x10000;

    if (--current == 0)
    {
        triggerInterrupt(INTERRUPT_TIMER_A);

        if (traceMgr && traceMgr->isEnabled())
            traceMgr->recordCiaTimer(getCIANumber(), 'A', timerA, true, makeCIAStamp());

        // Serial shift on Timer A underflow if CRA bit6 is enabled.
        if (timerAControl & 0x40)
        {
            const uint8_t bit = cntLevel ? 1u : 0u;

            shiftReg = static_cast<uint8_t>((shiftReg << 1) | (bit & 1));

            if (++shiftCount == 8)
            {
                serialDataRegister = shiftReg;
                shiftCount = 0;
                triggerInterrupt(INTERRUPT_SERIAL_SHIFT_REGISTER);
            }
        }

        // Cascade Timer B if CRB bit6 selects Timer A underflows.
        if (timerBControl & 0x40)
            handleTimerBCascade();

        const bool continuous = (timerAControl & 0x08) == 0;

        if (continuous)
            timerA = static_cast<uint16_t>((timerAHighByte << 8) | timerALowByte);
        else
        {
            timerA = static_cast<uint16_t>((static_cast<uint16_t>(timerAHighByte) << 8) | timerALowByte);
            timerAControl &= static_cast<uint8_t>(~0x01);
        }
    }
    else
        timerA = static_cast<uint16_t>(current);
}

void CIA6526::cntChangedB()
{
    const bool tbStarted = (timerBControl & 0x01) != 0;
    const bool tbCNT     = (timerBControl & 0x20) != 0;
    const bool tbCascade = (timerBControl & 0x40) != 0;

    // Timer B counts CNT rising edges only when CRB selects CNT,
    // and not when CRB selects Timer A cascade.
    if (!tbStarted || !tbCNT || tbCascade)
        return;

    uint32_t current = timerB ? timerB : 0x10000;

    if (--current == 0)
    {
        triggerInterrupt(INTERRUPT_TIMER_B);

        if (traceMgr && traceMgr->isEnabled())
            traceMgr->recordCiaTimer(getCIANumber(), 'B', timerB, true, makeCIAStamp());

        const bool continuous = (timerBControl & 0x08) == 0;

        if (continuous)
            timerB = static_cast<uint16_t>((timerBHighByte << 8) | timerBLowByte);
        else
        {
            timerB = static_cast<uint16_t>((static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte);
            timerBControl &= static_cast<uint8_t>(~0x01);
        }
    }
    else
        timerB = static_cast<uint16_t>(current);
}

void CIA6526::shiftSerialInput()
{
    // CRA bit 6:
    // 0 = serial input
    // 1 = serial output
    if (timerAControl & 0x40)
        return;

    // Receive one bit, most significant bit first.
    shiftReg = static_cast<uint8_t>((shiftReg << 1) | (spLevel ? 1u : 0u));

    ++shiftCount;

    if (shiftCount >= 8)
    {
        // Transfer the received byte into SDR.
        serialDataRegister = shiftReg;

        shiftReg = 0;
        shiftCount = 0;

        triggerInterrupt(INTERRUPT_SERIAL_SHIFT_REGISTER);
    }
}

void CIA6526::updateIRQLine()
{
    const bool active = (interruptStatus & 0x80) != 0;
    irqLineChanged(active);
}

void CIA6526::saveBaseState(StateWriter& wrtr) const
{
    wrtr.writeU8(portA);
    wrtr.writeU8(portB);
    wrtr.writeU8(ddrA);
    wrtr.writeU8(ddrB);

    wrtr.writeU8(timerALowByte);
    wrtr.writeU8(timerAHighByte);
    wrtr.writeU8(timerBLowByte);
    wrtr.writeU8(timerBHighByte);

    wrtr.writeU8(timerAControl);
    wrtr.writeU8(timerBControl);

    wrtr.writeU8(interruptStatus);
    wrtr.writeU8(interruptEnable);

    wrtr.writeU8(serialDataRegister);

    for (int i = 0; i < 4; ++i)
        wrtr.writeU8(todClock[i]);

    for (int i = 0; i < 4; ++i)
        wrtr.writeU8(todAlarm[i]);
}

bool CIA6526::loadBaseState(StateReader& rdr)
{
    if (!rdr.readU8(portA))                 return false;
    if (!rdr.readU8(portB))                 return false;
    if (!rdr.readU8(ddrA))                  return false;
    if (!rdr.readU8(ddrB))                  return false;

    if (!rdr.readU8(timerALowByte))         return false;
    if (!rdr.readU8(timerAHighByte))        return false;
    if (!rdr.readU8(timerBLowByte))         return false;
    if (!rdr.readU8(timerBHighByte))        return false;

    if (!rdr.readU8(timerAControl))         return false;
    if (!rdr.readU8(timerBControl))         return false;

    if (!rdr.readU8(interruptStatus))       return false;
    if (!rdr.readU8(interruptEnable))       return false;

    if (!rdr.readU8(serialDataRegister))    return false;

    for (int i = 0; i < 4; ++i)
        if (!rdr.readU8(todClock[i]))       return false;

    for (int i = 0; i < 4; ++i)
        if (!rdr.readU8(todAlarm[i]))       return false;

    return true;
}

uint8_t CIA6526::driveDataBus(uint8_t value)
{
    if (dataBus)
    {
        const DataBusLatch::Driver driver = getCIANumber() == 1 ? DataBusLatch::Driver::CIA1 : DataBusLatch::Driver::CIA2;
        const uint64_t cycle = cpu ? cpu->getTotalCycles() : 0;
        dataBus->drive(value, driver, cycle);
    }

    return value;
}

void CIA6526::saveBaseRuntimeState(StateWriter& wrtr) const
{
    wrtr.writeU8(static_cast<uint8_t>(mode_));

    wrtr.writeU16(timerA);
    wrtr.writeU16(timerASnap);
    wrtr.writeBool(timerALatched);

    wrtr.writeU16(timerB);
    wrtr.writeU16(timerBSnap);
    wrtr.writeBool(timerBLatched);

    for (int i = 0; i < 4; ++i)
        wrtr.writeU8(todLatch[i]);

    wrtr.writeBool(todLatched);
    wrtr.writeU32(todTicks);

    wrtr.writeBool(todAlarmSetMode);
    wrtr.writeBool(todAlarmTriggered);

    wrtr.writeBool(cntLevel);
    wrtr.writeBool(lastCNT);

    wrtr.writeU8(shiftReg);
    wrtr.writeU8(shiftCount);

    wrtr.writeBool(todStopped);

    wrtr.writeBool(spLevel);
}

bool CIA6526::loadBaseRuntimeState(StateReader& rdr, bool hasTODStopped, bool hasSPLevel)
{
    uint8_t modeTemp = 0;
    if (!rdr.readU8(modeTemp))              return false;
    mode_ = static_cast<VideoMode>(modeTemp);

    if (!rdr.readU16(timerA))               return false;
    if (!rdr.readU16(timerASnap))           return false;
    if (!rdr.readBool(timerALatched))       return false;

    if (!rdr.readU16(timerB))               return false;
    if (!rdr.readU16(timerBSnap))           return false;
    if (!rdr.readBool(timerBLatched))       return false;

    for (int i = 0; i < 4; ++i)
        if (!rdr.readU8(todLatch[i]))       return false;

    if (!rdr.readBool(todLatched))          return false;
    if (!rdr.readU32(todTicks))             return false;

    if (!rdr.readBool(todAlarmSetMode))     return false;
    if (!rdr.readBool(todAlarmTriggered))   return false;

    if (!rdr.readBool(cntLevel))            return false;
    if (!rdr.readBool(lastCNT))             return false;

    if (!rdr.readU8(shiftReg))              return false;
    if (!rdr.readU8(shiftCount))            return false;

    if (hasTODStopped)
    {
        if (!rdr.readBool(todStopped))
            return false;
    }
    else
    {
        // Legacy save states always advanced the TOD clock.
        todStopped = false;
    }

    if (hasSPLevel)
    {
        if (!rdr.readBool(spLevel))
            return false;
    }
    else
        spLevel = true;

    return true;
}

void CIA6526::postLoadState()
{
    // Normalize
    timerAControl &= 0xEF;
    timerBControl &= 0xEF;

    // Discard obsolete timer read snapshots.
    timerASnap = 0;
    timerALatched = false;

    timerBSnap = 0;
    timerBLatched = false;

    setMode(mode_);

    updateIRQLine();
}

void CIA6526::triggerInterrupt(InterruptBit interruptBit)
{
    interruptStatus |= interruptBit;

    // If this source was enabled when it occurred, latch the
    // master interrupt-request bit.
    if (interruptEnable & interruptBit)
        interruptStatus |= 0x80;

    if (traceMgr && traceMgr->isEnabled())
    {
        traceMgr->recordCiaICR(
            getCIANumber(),
            interruptStatus,
            (interruptStatus & 0x80) != 0,
            makeCIAStamp()
        );
    }

    updateIRQLine();
}

void CIA6526::clearIFR(InterruptBit interruptBit)
{
    interruptStatus &= ~interruptBit;

    if (traceMgr && traceMgr->isEnabled())
    {
        traceMgr->recordCiaICR(
            getCIANumber(),
            interruptStatus,
            (interruptStatus & interruptEnable & 0x1F) != 0,
            makeCIAStamp()
        );
    }

    updateIRQLine();
}

std::string CIA6526::dumpRegisters(const std::string& group) const
{
    std::stringstream out;
    out << std::hex << std::uppercase << std::setfill('0');

    auto hex2 = [&](uint8_t v)
    {
        std::ostringstream s;
        s << std::hex << std::uppercase << std::setfill('0')
          << std::setw(2) << int(v);
        return s.str();
    };

    auto hex4 = [&](uint16_t v)
    {
        std::ostringstream s;
        s << std::hex << std::uppercase << std::setfill('0')
          << std::setw(4) << v;
        return s.str();
    };

    // Compute generic effective port values.
    // CIA input bits read high unless externally driven by the derived chip.
    uint8_t invA = static_cast<uint8_t>(~ddrA);
    uint8_t invB = static_cast<uint8_t>(~ddrB);
    uint8_t effA = static_cast<uint8_t>((portA & ddrA) | invA);
    uint8_t effB = static_cast<uint8_t>((portB & ddrB) | invB);

    // Ports
    if (group == "port" || group == "all")
    {
        out << "\nPort Registers\n\n";

        out << "PORT A (latch)             = $" << hex2(portA) << "\n";
        out << "PORT A DDR                 = $" << hex2(ddrA) << "\n";
        out << "PORT A (effective)         = $" << hex2(effA) << "\n";

        out << "PORT B (latch)             = $" << hex2(portB) << "\n";
        out << "PORT B DDR                 = $" << hex2(ddrB) << "\n";
        out << "PORT B (effective)         = $" << hex2(effB) << "\n";
    }

    // Timers
    if (group == "timer" || group == "all")
    {
        auto decodeCRA = [&](uint8_t cr)
        {
            std::ostringstream s;

            s << "Start:" << ((cr & 0x01) ? "On" : "Off")
              << " PBON:" << ((cr & 0x02) ? "Yes" : "No")
              << " OUTMODE:" << ((cr & 0x04) ? "Toggle" : "Pulse")
              << " Mode:" << ((cr & 0x08) ? "One-shot" : "Continuous")
              << " Load:" << ((cr & 0x10) ? "Yes" : "No")
              << " Clock:" << ((cr & 0x20) ? "CNT" : "PHI2");

            return s.str();
        };

        auto decodeCRB = [&](uint8_t cr)
        {
            std::ostringstream s;

            s << "Start:" << ((cr & 0x01) ? "On" : "Off")
              << " PBON:" << ((cr & 0x02) ? "Yes" : "No")
              << " OUTMODE:" << ((cr & 0x04) ? "Toggle" : "Pulse")
              << " Mode:" << ((cr & 0x08) ? "One-shot" : "Continuous")
              << " Load:" << ((cr & 0x10) ? "Yes" : "No")
              << " Clock:" << (((cr & 0x60) == 0x00) ? "PHI2" :
                                ((cr & 0x60) == 0x20) ? "CNT" :
                                ((cr & 0x60) == 0x40) ? "TimerA" :
                                                         "TimerA+CNT");

            return s.str();
        };

        out << "\nTimer Registers\n\n";

        out << "Timer A Latch Low          = $" << hex2(timerALowByte)  << "\n";
        out << "Timer A Latch High         = $" << hex2(timerAHighByte) << "\n";
        out << "Timer A Current            = $" << hex4(timerA) << "\n";
        out << "Timer A Control Register   = $" << hex2(timerAControl)
            << "  [" << decodeCRA(timerAControl) << "]\n";

        out << "Timer B Latch Low          = $" << hex2(timerBLowByte)  << "\n";
        out << "Timer B Latch High         = $" << hex2(timerBHighByte) << "\n";
        out << "Timer B Current            = $" << hex4(timerB) << "\n";
        out << "Timer B Control Register   = $" << hex2(timerBControl)
            << "  [" << decodeCRB(timerBControl) << "]\n";
    }

    // TOD
    if (group == "tod" || group == "all")
    {
        out << "\nTOD Registers\n\n";

        out << "Current TOD                = "
            << hex2(todClock[3]) << ":"
            << hex2(todClock[2]) << ":"
            << hex2(todClock[1]) << "."
            << hex2(todClock[0]) << "\n";

        out << "TOD Alarm                  = "
            << hex2(todAlarm[3]) << ":"
            << hex2(todAlarm[2]) << ":"
            << hex2(todAlarm[1]) << "."
            << hex2(todAlarm[0]) << "\n";

        out << "TOD Latch                  = "
            << hex2(todLatch[3]) << ":"
            << hex2(todLatch[2]) << ":"
            << hex2(todLatch[1]) << "."
            << hex2(todLatch[0]) << "\n";

        out << "TOD Alarm Set Mode         = "
            << (todAlarmSetMode ? "Yes" : "No") << "\n";
    }

    // Interrupts
    if (group == "icr" || group == "all")
    {
        const bool masterPending = (interruptStatus & 0x80) != 0;

        out << "\nInterrupt Registers\n\n";

        out << "Interrupt Status (IFR)     = $" << hex2(interruptStatus) << "  [";

        if (interruptStatus & INTERRUPT_TIMER_A)
            out << " TA";

        if (interruptStatus & INTERRUPT_TIMER_B)
            out << " TB";

        if (interruptStatus & INTERRUPT_TOD_ALARM)
            out << " TOD";

        if (interruptStatus & INTERRUPT_SERIAL_SHIFT_REGISTER)
            out << " SR";

        if (interruptStatus & INTERRUPT_FLAG_LINE)
            out << " FLAG";

        out << " ]  Master Pending: "
            << (masterPending ? "Yes" : "No") << "\n";

        out << "Interrupt Enable (IER)     = $"
            << hex2(interruptEnable) << "\n";
    }

    // Serial
    if (group == "serial" || group == "all")
    {
        out << "\nSerial Register\n\n";
        out << "Serial Data Register       = $"
            << hex2(serialDataRegister) << "\n";
    }

    if (group == "mode" || group == "all")
    {
        auto timerBClockSourceName = [&]()
        {
            switch (getTimerBClockSource())
            {
                case TimerBClockSource::Phi2:
                    return "PHI2";

                case TimerBClockSource::CNT:
                    return "CNT";

                case TimerBClockSource::TimerA:
                    return "Timer A";

                case TimerBClockSource::TimerAWithCNT:
                    return "Timer A + CNT";
            }

            return "PHI2";
        };

        out << "\nControl / Clock Sources\n\n";

        out << "Timer A Clock Source       = "
            << ((timerAControl & 0x20) ? "CNT" : "PHI2") << "\n";

        out << "Timer B Clock Source       = "
            << timerBClockSourceName() << "\n";

        out << "CNT Line Level             = "
            << (cntLevel ? "High" : "Low") << "\n";
    }

    return out.str();
}

void CIA6526::setIERExact(uint8_t mask)
{
    interruptEnable = mask & 0x1F;

    // Newly enabled pending sources assert the IRQ.
    if (interruptStatus & interruptEnable & 0x1F)
        interruptStatus |= 0x80;

    updateIRQLine();
}

CIA6526::CIARegisterDebugSnapshot CIA6526::getRegisterDebugSnapshot() const
{
    CIARegisterDebugSnapshot view;

    // Port output latches
    view.registers[0x00] = portA;
    view.registers[0x01] = portB;

    // Data direction registers
    view.registers[0x02] = ddrA;
    view.registers[0x03] = ddrB;

    // Live timer counters
    view.registers[0x04] = timerA & 0xFF;
    view.registers[0x05] = (timerA >> 8) & 0xFF;

    view.registers[0x06] = timerB & 0xFF;
    view.registers[0x07] = (timerB >> 8) & 0xFF;

    // TOD registers
    const auto* tod = todLatched ? todLatch : todClock;

    view.registers[0x08] = binaryToBCD(tod[0]);
    view.registers[0x09] = binaryToBCD(tod[1]);
    view.registers[0x0A] = binaryToBCD(tod[2]);
    view.registers[0x0B] = encodeTODHour(tod[3]);

    // Serial data register
    view.registers[0x0C] = serialDataRegister;

    // Interrupt control register
    view.registers[0x0D] = interruptStatus & 0x9F;

    // Control registers
    view.registers[0x0E] = timerAControl & 0xEF;
    view.registers[0x0F] = (timerBControl & 0x6F) | (todAlarmSetMode ? 0x80 : 0x00);

    // Timer reload latches
    view.timerALatch = (static_cast<uint16_t>(timerAHighByte) << 8) | timerALowByte;
    view.timerBLatch = (static_cast<uint16_t>(timerBHighByte) << 8) | timerBLowByte;

    // Interrupt state
    view.irqMask = getIER();
    view.irqStatus = getIFR();
    view.irqAsserted = irqLineActive();

    // Internal TOD state
    for (int i = 0; i < 4; ++i)
    {
        view.todClock[i] = todClock[i];
        view.todAlarm[i] = todAlarm[i];
    }

    view.todStopped = todStopped;
    view.todLatched = todLatched;
    view.todAlarmSetMode = todAlarmSetMode;

    // Serial interface
    view.cntLevel = cntLevel;
    view.spLevel = spLevel;

    view.shiftRegister = shiftReg;
    view.shiftCount = shiftCount;

    return view;
}
