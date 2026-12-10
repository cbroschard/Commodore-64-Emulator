// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <iomanip>
#include <stdexcept>
#include "Debug/IECCommand.h"
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"

IECCommand::IECCommand() = default;

IECCommand::~IECCommand() = default;

int IECCommand::order() const
{
    return 5;
}

std::string IECCommand::name() const
{
    return "iec";
}

std::string IECCommand::category() const
{
    return "Drives and IEC Bus";
}

std::string IECCommand::shortHelp() const
{
    return "iec       - IEC bus lines & protocol";
}

std::string IECCommand::help() const
{
    return R"(iec  - Show IEC serial bus status

Usage:
  iec [subcmd]

Subcommands:
  (none), all   Show full IEC status:
    - Bus line levels (ATN/CLK/DATA/SRQ)
    - C64/peripheral drivers (who pulls low)
    - Protocol state (IDLE/TALK/LISTEN/...)
    - Current talker & listeners
    - Registered devices

  rom [on|off]  Show or set ROM-controlled IEC protocol mode

  bus           Show bus line levels only:
                ATN / CLK / DATA / SRQ as H (released/high)
                or L (pulled low)

  drivers       Show which side is pulling lines low:
                C64 vs peripherals, 0 = pulling low, 1 = released

  state         Show IEC protocol state plus current
                talker/listeners only

  devices       List attached IEC devices, e.g. #8 #9 #10

  device <n>    Show detailed info for device number <n> (if attached)

  history          Show all recorded IEC timing events
  history <count>  Show the most recent N IEC timing events
  history clear    Clear IEC timing history
  history status   Show IEC history utilization
)";
}

void IECCommand::execute(MLMonitor& mon, const std::vector<std::string>& args)
{
    IECBus* iecBus = mon.mlmonitorbackend()->getIECBus();
    if (!iecBus)
    {
        std::cout << "Bus not attached!\n";
        return;
    }

    auto bit = [](bool drivesLow) { return drivesLow ? '0' : '1'; }; // 0 = pulling low

    // Subcommand (if any)
    std::string sub;
    if (!args.empty() && args.size() >= 2)
        sub = args[1];

    // Help
    if (!sub.empty() && isHelp(sub))
    {
        std::cout << help();
        return;
    }

    if (sub == "rom")
    {
        if (args.size() < 3)
        {
            std::cout << "IEC mode: ROM-controlled protocol "
                      << (iecBus->isRomControlledIEC() ? "enabled" : "disabled")
                      << "\n";
            return;
        }

        if (args[2] == "on")
        {
            iecBus->setRomControlledIEC(true);
            std::cout << "IEC mode: ROM-controlled protocol enabled\n";
            return;
        }

        if (args[2] == "off")
        {
            iecBus->setRomControlledIEC(false);
            std::cout << "IEC mode: ROM-controlled protocol disabled\n";
            return;
        }

        std::cout << "Usage: iec rom on|off\n";
        return;
    }

    // === device <n> special-case ===
    if (sub == "device")
    {
        if (args.size() < 3)
        {
            std::cout << "Usage: iec device <n>\n";
            return;
        }

        std::string devArg = args[2];
        // Allow "device #8" as well as "device 8"
        if (!devArg.empty() && devArg[0] == '#')
            devArg.erase(0, 1);

        int devNum = -1;
        try
        {
            devNum = std::stoi(devArg);
        }
        catch (...)
        {
            std::cout << "Invalid device number: " << devArg << "\n";
            return;
        }

        const auto devMap = iecBus->getRegisteredPeripherals();
        auto it = devMap.find(static_cast<uint8_t>(devNum));

        if (it == devMap.end() || !it->second)
        {
            std::cout << "Device #" << devNum << " is not attached to the IEC bus.\n";
            return;
        }

        Peripheral* dev = it->second;

        // Talker / listener status
        Peripheral* talker = iecBus->getCurrentTalker();
        const auto& listeners = iecBus->getCurrentListeners();

        bool isTalker   = (talker == dev);
        bool isListener = false;
        for (auto* l : listeners)
        {
            if (l == dev)
            {
                isListener = true;
                break;
            }
        }

        // State string (same mapping as in the state block)
        const char* stateStr = "UNKNOWN";
        switch (iecBus->getState())
        {
            case IECBus::State::IDLE:      stateStr = "IDLE";      break;
            case IECBus::State::ATTENTION: stateStr = "ATTENTION"; break;
            case IECBus::State::TALK:      stateStr = "TALK";      break;
            case IECBus::State::LISTEN:    stateStr = "LISTEN";    break;
            case IECBus::State::UNLISTEN:  stateStr = "UNLISTEN";  break;
            case IECBus::State::UNTALK:    stateStr = "UNTALK";    break;
        }

        std::cout << "IEC device #" << devNum << ":\n";
        std::cout << "  Attached:          yes\n";
        std::cout << "  Legacy/software state: " << stateStr << "\n";
        std::cout << "  Legacy talking:        " << (isTalker ? "yes" : "no") << "\n";
        std::cout << "  Legacy listening:      " << (isListener ? "yes" : "no") << "\n";

        if (iecBus->isRomControlledIEC())
        {
            std::cout << "  Note: ROM-controlled IEC is enabled; "
                      << "legacy fields are debug-only.\n";
        }

        std::cout << "\n";

        const auto electrical = iecBus->snapshotDeviceElectrical(devNum);

        std::cout << "  Electrical signaling:\n";

        std::cout << "    IECDevice registered: "
                  << (electrical.hasIECDevice ? "yes" : "no")
                  << "\n";

        std::cout << "    Legacy Peripheral:\n"
                  << "      CLK=" << electrical.legacyClkLow
                  << " DATA=" << electrical.legacyDataLow
                  << " ATN=" << electrical.legacyAtnLow
                  << "\n";

        std::cout << "    IECDevice:\n"
                  << "      CLK=" << electrical.iecClkLow
                  << " DATA=" << electrical.iecDataLow
                  << " ATN=" << electrical.iecAtnLow
                  << "\n";

        return; // 'device' doesn’t show the global sections
    }

    if (sub == "history")
    {
        const auto& history = iecBus->getTraceHistory();
        const size_t count = iecBus->getTraceCount();
        const size_t capacity = history.size();
        const size_t writeIndex = iecBus->getTraceWriteIndex();

        size_t requestedCount = count;

        if (args.size() > 3)
        {
            std::cout << "Usage: iec history [count|clear|status]\n";
            return;
        }

        if (args.size() >= 3)
        {
            const std::string& option = args[2];

            if (option == "clear")
            {
                iecBus->clearTraceHistory();

                std::cout << "IEC trace history cleared.\n";
                return;
            }

            if (option == "status")
            {
                std::cout
                    << "IEC trace history:\n"
                    << "  Capacity: " << capacity << "\n"
                    << "  Recorded: " << count << "\n"
                    << "  Available: " << (capacity - count) << "\n"
                    << "  Write index: " << writeIndex << "\n";

                return;
            }

            try
            {
                size_t parsed = 0;

                if (option.empty() ||
                    option.find_first_not_of("0123456789")
                        != std::string::npos)
                {
                    throw std::invalid_argument("count");
                }

                const auto n = std::stoull(option, &parsed);

                if (parsed != option.size() || n == 0)
                    throw std::invalid_argument("count");

                requestedCount = static_cast<size_t>(
                    std::min<unsigned long long>(n, count));
            }
            catch (...)
            {
                std::cout
                    << "Usage: iec history [count|clear|status]\n";

                return;
            }
        }

        std::cout << "IEC history ("
                  << requestedCount << " of "
                  << count << " events):\n";

        if (requestedCount == 0)
        {
            std::cout << "  No events recorded.\n";
            return;
        }

        const size_t start = (writeIndex + capacity - requestedCount) % capacity;

        // Resolved electrical wire level.
        auto hl = [](bool high)
        {
            return high ? 'H' : 'L';
        };

        // Individual driver contribution.
        auto driver = [](bool low)
        {
            return low ? 'L' : 'R';
        };

        std::cout
            << "  Bus: H=high, L=low\n"
            << "  Drivers: R=released, L=pulling low\n"
            << "  Cycles are local to the source CPU.\n"
            << "  SEQ identifies chronological event order.\n\n";

        for (size_t i = 0; i < requestedCount; ++i)
        {
            const auto& e = history[(start + i) % capacity];

            if (!e.valid)
                continue;

            const char* type = "UNKNOWN";

            switch (e.type)
            {
                case IECBus::TraceType::C64Read:
                    type = "C64 READ";
                    break;

                case IECBus::TraceType::C64Output:
                    type = "C64 OUT";
                    break;

                case IECBus::TraceType::PeripheralClk:
                    type = "DRV CLK";
                    break;

                case IECBus::TraceType::PeripheralData:
                    type = "DRV DATA";
                    break;

                case IECBus::TraceType::BusChange:
                    type = "BUS";
                    break;

                case IECBus::TraceType::DriveCIARead:
                    type = "DRV CIA READ";
                    break;

                case IECBus::TraceType::DriveCIAWrite:
                    type = "DRV CIA WRITE";
                    break;
            }

            std::cout
                << std::dec
                << "  SEQ=" << e.sequence
                << " " << type;

            // CPU timestamps are meaningful for CPU-originated
            // events, not generic electrical bus changes.
            if (e.type == IECBus::TraceType::C64Read ||
                e.type == IECBus::TraceType::C64Output ||
                e.type == IECBus::TraceType::DriveCIARead ||
                e.type == IECBus::TraceType::DriveCIAWrite)
            {
                std::cout
                    << " cyc=" << e.cpuCycle
                    << " PC=$"
                    << std::hex << std::uppercase
                    << std::setw(4) << std::setfill('0')
                    << e.pc
                    << std::dec << std::setfill(' ');
            }

            if (e.deviceNumber >= 0)
                std::cout << " dev=" << e.deviceNumber;

            // Resolved bus levels.
            std::cout
                << " ATN=" << hl(e.atnHigh)
                << " CLK=" << hl(e.clkHigh)
                << " DATA=" << hl(e.dataHigh)
                << " SRQ=" << hl(e.srqHigh);

            // C64-side electrical contributions.
            std::cout
                << " C64[A=" << driver(e.c64AtnLow)
                << " C=" << driver(e.c64ClkLow)
                << " D=" << driver(e.c64DataLow)
                << "]";

            // Peripheral-side electrical contributions.
            std::cout
                << " PER[A=" << driver(e.peripheralAtnLow)
                << " C=" << driver(e.peripheralClkLow)
                << " D=" << driver(e.peripheralDataLow)
                << "]";

            if (e.type == IECBus::TraceType::C64Read)
            {
                std::cout
                    << " DD00=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << static_cast<unsigned>(e.value);
            }

            if (e.type == IECBus::TraceType::C64Output &&
                e.c64PortValid)
            {
                std::cout
                    << " PRA=$"
                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << static_cast<unsigned>(e.c64PRA)

                    << " DDRA=$"
                    << std::setw(2)
                    << static_cast<unsigned>(e.c64DDRA);
            }

            if (e.type == IECBus::TraceType::DriveCIARead || e.type == IECBus::TraceType::DriveCIAWrite)
            {
                std::cout
                    << (e.type == IECBus::TraceType::DriveCIAWrite
                        ? " WRITE=$"
                        : " READ=$")

                    << std::hex << std::uppercase
                    << std::setw(2) << std::setfill('0')
                    << static_cast<unsigned>(e.value)

                    << " PRB=$"
                    << std::setw(2)
                    << static_cast<unsigned>(e.drivePRB)

                    << " DDRB=$"
                    << std::setw(2)
                    << static_cast<unsigned>(e.driveDDRB)

                    << " PINS=$"
                    << std::setw(2)
                    << static_cast<unsigned>(e.drivePins);
            }

            std::cout
                << std::dec
                << std::setfill(' ')
                << "\n";
        }

        return;
    }

    // Do we want the full view?
    bool wantAll = (args.size() == 1 || sub == "all");

    if (wantAll)
    {
        std::cout << "IEC protocol mode:\n";
        std::cout << "  ROM-controlled protocol: "
                  << (iecBus->isRomControlledIEC() ? "ON" : "OFF")
                  << "\n\n";

        std::cout << iecBus->debugPhysicalSnapshotString() << "\n";
    }

    // Unknown subcommand?
    if (args.size() >= 2 &&
        !wantAll &&
        sub != "bus" &&
        sub != "drivers" &&
        sub != "state" &&
        sub != "devices")
    {
        std::cout << "Unknown subcommand '" << sub
                  << "'. Type 'iec ?' for help.\n";
        return;
    }

    // === BUS ===
    if (wantAll || sub == "bus")
    {
        const IECBusLines& lines = iecBus->getBusLines();
        bool srq = iecBus->getSRQLine();

        auto hl = [](bool v) { return v ? 'H' : 'L'; }; // H/L for lines

        std::cout << "IEC bus:\n";
        std::cout << "  Lines: ATN=" << hl(lines.atn)
                  << "  CLK="  << hl(lines.clk)
                  << "  DATA=" << hl(lines.data)
                  << "  SRQ="  << hl(srq) << "\n";
        std::cout << "         (H = released/high, L = pulled low)\n\n";
    }

    // === DRIVERS ===
    if (wantAll || sub == "drivers")
    {
        std::cout << "Drivers (0 = pulling low, 1 = released):\n";
        std::cout << "  C64:         ATN=" << bit(iecBus->getC64DrivesAtnLow())
                  << "  CLK="  << bit(iecBus->getC64DrivesClkLow())
                  << "  DATA=" << bit(iecBus->getC64DrivesDataLow())
                  << "\n";
        std::cout << "  Peripherals: ATN=" << bit(iecBus->getPeripheralDrivesAtnLow())
                  << "  CLK="  << bit(iecBus->getPeripheralDrivesClkLow())
                  << "  DATA=" << bit(iecBus->getPeripheralDrivesDataLow())
                  << "\n\n";
    }

    // === STATE ===
    if (wantAll || sub == "state")
    {
        const char* stateStr = "UNKNOWN";
        switch (iecBus->getState())
        {
            case IECBus::State::IDLE:      stateStr = "IDLE";      break;
            case IECBus::State::ATTENTION: stateStr = "ATTENTION"; break;
            case IECBus::State::TALK:      stateStr = "TALK";      break;
            case IECBus::State::LISTEN:    stateStr = "LISTEN";    break;
            case IECBus::State::UNLISTEN:  stateStr = "UNLISTEN";  break;
            case IECBus::State::UNTALK:    stateStr = "UNTALK";    break;
        }

        std::cout << "Legacy/software IEC decode:\n";
        std::cout << "  Mode: " << stateStr << "\n";

        if (iecBus->isRomControlledIEC())
        {
            std::cout << "  Note: ROM-controlled IEC is enabled; "
                      << "legacy talk/listen fields are debug-only.\n";
        }

        std::cout << "\n";
        std::cout << "Legacy talker / listeners:\n";

        Peripheral* talker = iecBus->getCurrentTalker();

        if (talker)
        {
            std::cout << "  Current talker:    #"
                      << talker->getDeviceNumber() << "\n";
        }
        else
        {
            std::cout << "  Current talker:    (none)\n";
        }

        const auto& listeners = iecBus->getCurrentListeners();
        std::cout << "  Current listeners: ";
        if (listeners.empty())
        {
            std::cout << "(none)\n";
        }
        else
        {
            bool first = true;
            for (auto* dev : listeners)
            {
                if (!dev) continue;
                if (!first) std::cout << ' ';
                std::cout << "#" << dev->getDeviceNumber();
                first = false;
            }
            std::cout << "\n";
        }
        std::cout << "\n";
    }

    // === DEVICES ===
    if (wantAll || sub == "devices")
    {
        const auto devMap = iecBus->getRegisteredPeripherals();
        std::cout << "Devices:\n";
        if (devMap.empty())
        {
            std::cout << "  (none)\n";
        }
        else
        {
            for (const auto& [num, dev] : devMap)
            {
                if (!dev) continue;
                std::cout << "  #" << static_cast<int>(num) << "\n";
            }
        }
    }
}
