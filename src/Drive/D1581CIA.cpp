// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Drive/D1581CIA.h"
#include "Drive/D1581.h"
#include "IEC/IECBus.h"

D1581CIA::D1581CIA() :
    parentPeripheral(nullptr),
    iecAtnInLow(false),
    iecClkInLow(false),
    iecDataInLow(false),
    iecSrqInLow(false),
    lastAtnLow(false),
    updating(false)
{

}

D1581CIA::~D1581CIA() = default;

void D1581CIA::reset()
{
    DriveCIA::reset();

    iecAtnInLow  = false;
    iecClkInLow  = false;
    iecDataInLow = false;
    iecSrqInLow  = false;
    lastAtnLow   = false;

    updating     = false;

    setPortAPins(0xFF);
    setPortBPins(0xFF);

    // Clear IEC diagnostic history.
    for (auto& entry : iecWriteHistory)
        entry = {};

    for (auto& entry : iecReadHistory)
        entry = {};

    iecWriteHistoryPos = 0;
    iecReadHistoryPos = 0;

    lastReadValue = 0xFF;
    sameReadCount = 0;
}

void D1581CIA::setIECInputs(bool atnLow, bool clkLow, bool dataLow, bool srqLow)
{
    const bool atnChanged = (atnLow != iecAtnInLow);

    // Update cached electrical input states.
    iecAtnInLow  = atnLow;
    iecClkInLow  = clkLow;
    iecDataInLow = dataLow;
    iecSrqInLow  = srqLow;

    // ATN drives the CIA FLAG input.
    if (atnChanged)
    {
        if (!lastAtnLow && iecAtnInLow)
            setFlagLine(false);
        else if (lastAtnLow && !iecAtnInLow)
            setFlagLine(true);

        lastAtnLow = iecAtnInLow;
    }

    // Update hardware serial inputs.
    setSPLine(!iecDataInLow);
    setCNTLine(!iecSrqInLow);

    // Input changes must always reach the CIA pins,
    // even during an output update.
    updateInputPins();

    // ATN can affect the hardware acknowledgment
    // circuitry and therefore the DATA output.
    if (atnChanged)
        refreshIECPortState();
}

void D1581CIA::refreshIECPortState()
{
    if (!updating)
    {
        updating = true;
        applyIECOutputs();
        updating = false;
    }

    // Input refresh must not be suppressed
    // by the output recursion guard.
    updateInputPins();
}

void D1581CIA::primeAtnLevel(bool atnLow)
{
    lastAtnLow = atnLow;
}

uint8_t D1581CIA::makePortBPins() const
{
    uint8_t pins = 0xFF;

    const auto o = decodeIECOutputs();

    const bool resolvedAtnLow  = iecAtnInLow;
    const bool resolvedClkLow  = iecClkInLow  || o.clkOutAssertLow;
    const bool resolvedDataLow = iecDataInLow || o.atnAckDataLow || o.datOutAssertLow;

    if (resolvedAtnLow)
        pins |= PRB_ATNIN;
    else
        pins &= static_cast<uint8_t>(~PRB_ATNIN);

    if (resolvedClkLow)
        pins |= PRB_CLKIN;
    else
        pins &= static_cast<uint8_t>(~PRB_CLKIN);

    if (resolvedDataLow)
        pins |= PRB_DATAIN;
    else
        pins &= static_cast<uint8_t>(~PRB_DATAIN);

    if (auto* d = drive())
    {
        if (d->isDiskWriteProtected())
            pins &= static_cast<uint8_t>(~PRB_WRTPRO);
        else
            pins |= PRB_WRTPRO;
    }

    return pins;
}

void D1581CIA::updateInputPins()
{
    uint8_t portA = 0xFF;
    uint8_t portB = makePortBPins();

    if (auto* d = drive())
    {
        // PA1 /DRVRDY or /RDY: active low.
        // Ready should assert low when disk is loaded and motor is on.
        if (d->isDiskLoaded() && d->isMotorOn())
            portA &= static_cast<uint8_t>(~PRA_DRVRDY);
        else
            portA |= PRA_DRVRDY;

        portA |= PRA_DSKCH;

        const int devOffset = d->getDeviceNumber() - 8;

        // PA3 is the low device-number bit.
        if ((devOffset & 0x01) == 0)
            portA &= static_cast<uint8_t>(~PRA_DEVSW2);
        else
            portA |= PRA_DEVSW2;

        // PA4 is the high device-number bit.
        if ((devOffset & 0x02) == 0)
            portA &= static_cast<uint8_t>(~PRA_DEVSW1);
        else
            portA |= PRA_DEVSW1;
    }

    setPortAPins(portA);
    setPortBPins(portB);
}

void D1581CIA::applyIECOutputs()
{
    auto* d = drive();
    if (!d)
        return;

    const auto o = decodeIECOutputs();

    d->peripheralAssertData(o.finalDataLow);
    d->peripheralAssertClk(o.finalClkLow);
}

void D1581CIA::portAOutputChanged(uint8_t pra, uint8_t ddra)
{
    auto* d = drive();
    if (!d)
        return;

    if (ddra & PRA_SIDE)
    {
        const uint8_t outA = static_cast<uint8_t>(pra & ddra);
        const uint8_t side = (outA & PRA_SIDE) ? 1 : 0;
        d->setCurrentSide(side);
    }

    if (ddra & PRA_MOTOR)
    {
        if ((pra & PRA_MOTOR) == 0)
            d->startMotor();
        else
            d->stopMotor();
    }

    if (ddra & PRA_ACTLED)
    {
        const bool ledOn = (pra & PRA_ACTLED) != 0;
        d->setActivityLed(ledOn);
    }

    refreshIECPortState();
}

void D1581CIA::portBOutputChanged(uint8_t prb, uint8_t ddrb)
{
    (void)prb;
    (void)ddrb;

    refreshIECPortState();
}

void D1581CIA::irqLineChanged(bool active)
{
    (void)active;

    if (auto* d = drive())
        d->updateIRQ();
}

void D1581CIA::serialOutputBit(bool bit)
{
    auto* d = drive();
    if (!d)
        return;

    // IEC lines are active-low.
    // For a serial data bit:
    // bit 1 -> release DATA
    // bit 0 -> pull DATA low
    d->peripheralAssertData(!bit);
}

void D1581CIA::serialOutputClockPulse()
{
    auto* d = drive();
    if (!d)
        return;

    d->peripheralAssertSrq(true);
    d->peripheralAssertSrq(false);
}

void D1581CIA::serialOutputFinished()
{
    auto* d = drive();
    if (d)
    {
        d->peripheralAssertData(false);
        d->peripheralAssertSrq(false);
    }
}

D1581* D1581CIA::drive() const
{
    return parentPeripheral ? static_cast<D1581*>(parentPeripheral) : nullptr;
}

DriveCIABase::ciaIECDecodeView D1581CIA::getIECDecodeView() const
{
    DriveCIABase::ciaIECDecodeView v;

    v.available = true;
    v.modelName = "1581";

    v.pr  = getPortBOutputRegister();
    v.ddr = getDDRB();

    v.rawPortAPins = getPortAPinsDebug();
    v.rawPortBPins = getPortBPinsDebug();

    v.atnInLow  = iecAtnInLow;
    v.clkInLow  = iecClkInLow;
    v.dataInLow = iecDataInLow;
    v.srqInLow  = iecSrqInLow;

    const auto o = decodeIECOutputs();

    v.busDirOutput    = o.busDirOutput;
    v.atnAckDataLow   = o.atnAckDataLow;
    v.datOutAssertLow = o.datOutAssertLow;
    v.clkOutAssertLow = o.clkOutAssertLow;
    v.finalDataLow    = o.finalDataLow;
    v.finalClkLow     = o.finalClkLow;

    v.resolvedAtnLow  = iecAtnInLow;
    v.resolvedClkLow  = iecClkInLow  || v.clkOutAssertLow;
    v.resolvedDataLow = iecDataInLow || v.atnAckDataLow || v.datOutAssertLow;

    v.finalDataLow = v.atnAckDataLow || v.datOutAssertLow;
    v.finalClkLow  = v.clkOutAssertLow;

    // Copy write history in chronological order.
    for (uint32_t i = 0; i < IEC_WRITE_HISTORY_CAPACITY; ++i)
    {
        const uint32_t src = (iecWriteHistoryPos + i) % IEC_WRITE_HISTORY_CAPACITY;
        v.writeHistory[i] = iecWriteHistory[src];
    }

    // Copy read history in chronological order.
    for (uint32_t i = 0; i < IEC_READ_HISTORY_CAPACITY; ++i)
    {
        const uint32_t src = (iecReadHistoryPos + i) % IEC_READ_HISTORY_CAPACITY;
        v.readHistory[i] = iecReadHistory[src];
    }

    v.sameReadCount = sameReadCount;
    v.lastReadValue = lastReadValue;

    return v;
}

D1581CIA::IECOutputDecode D1581CIA::decodeIECOutputs() const
{
    IECOutputDecode d{};

    const uint8_t prb  = getPortBOutputRegister();
    const uint8_t ddrb = getDDRB();

    d.busDirOutput =
        ((ddrb & PRB_BUSDIR) != 0) &&
        ((prb  & PRB_BUSDIR) == 0);

    d.atnAckDataLow =
        ((ddrb & PRB_ATNACK) != 0) &&
        ((prb  & PRB_ATNACK) != 0) &&
        iecAtnInLow;

    d.datOutAssertLow =
        d.busDirOutput &&
       ((ddrb & PRB_DATOUT) != 0) &&
        ((prb  & PRB_DATOUT) != 0);

    d.clkOutAssertLow =
        d.busDirOutput &&
        ((ddrb & PRB_CLKOUT) != 0) &&
        ((prb  & PRB_CLKOUT) != 0);

    d.finalDataLow = d.atnAckDataLow || d.datOutAssertLow;
    d.finalClkLow  = d.clkOutAssertLow;

    return d;
}

void D1581CIA::recordIECWrite(uint16_t pc, uint16_t retTarget, uint16_t address, uint8_t reg, uint8_t value)
{
    IECWriteTrace& e = iecWriteHistory[iecWriteHistoryPos];

    e.valid = true;
    e.pc = pc;
    e.retTarget = retTarget;
    e.address = address;
    e.reg = reg;
    e.value = value;
    e.prAfter = getPortBOutputRegister();
    e.ddrAfter = getDDRB();

    // Record Port B writes in the shared IEC timeline.
    if (reg == 1)
    {
        if (auto* d = drive())
        {
            if (auto* cpu = d->getDriveCPU())
            {
                if (d->iecBus)
                {
                    d->iecBus->recordDriveCIAWrite(d->getDeviceNumber(), cpu->getCycleDebugState().totalCycles, pc, value, e.prAfter, e.ddrAfter,
                        getPortBPinsDebug());
                }
            }
        }
    }

    iecWriteHistoryPos = (iecWriteHistoryPos + 1) % IEC_WRITE_HISTORY_CAPACITY;
}

void D1581CIA::recordDebugCIARead(uint16_t pc, uint16_t retTarget, uint16_t address, uint8_t reg, uint8_t value)
{
    if (value == lastReadValue)
        ++sameReadCount;
    else
    {
        lastReadValue = value;
        sameReadCount = 0;
    }

    IECReadTrace& e = iecReadHistory[iecReadHistoryPos];

    // Clear previously recorded data in this slot.
    e = {};

    e.valid = true;
    e.pc = pc;
    e.retTarget = retTarget;
    e.address = address;
    e.reg = reg;
    e.value = value;

    // CIA register and electrical pin state.
    e.portB = getPortBOutputRegister();
    e.ddrB = getDDRB();
    e.rawPins = getPortBPinsDebug();

    // Default to cached IEC inputs.
    e.atnLow = iecAtnInLow;
    e.clkLow = iecClkInLow;
    e.dataLow = iecDataInLow;
    e.srqLow = iecSrqInLow;

    // Capture resolved electrical bus levels.
    if (auto* d = drive())
    {
        e.atnLow = d->getAtnLineLow();
        e.clkLow = d->getClkLineLow();
        e.dataLow = d->getDataLineLow();

        if (d->iecBus)
            e.srqLow = !d->iecBus->readSrqLine();

        if (auto* cpu = d->getDriveCPU())
        {
            e.cycle = cpu->getCycleDebugState().totalCycles;
            e.timingAvailable = true;

            // Record Port B reads in the shared IEC timeline.
            if (d->iecBus && reg == 1)
                d->iecBus->recordDriveCIARead(d->getDeviceNumber(), e.cycle, pc, value, e.portB, e.ddrB, e.rawPins);
        }
            }

    // Advance circular buffer.
    iecReadHistoryPos = (iecReadHistoryPos + 1) % IEC_READ_HISTORY_CAPACITY;
}
