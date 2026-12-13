// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Debug/MLMonitor.h"
#include "Debug/MLMonitorBackend.h"
#include "Debug/SIDCommand.h"

SIDCommand::SIDCommand() = default;

SIDCommand::~SIDCommand() = default;

int SIDCommand::order() const
{
    return 1;
}

std::string SIDCommand::name() const
{
    return "sid";
}

std::string SIDCommand::category() const
{
    return "Chip/SID";
}

std::string SIDCommand::shortHelp() const
{
    return "sid       - Manage SID chips, inspect registers, and diagnose audio";
}

std::string SIDCommand::help() const
{
    return R"(sid - SID chip management and inspection commands

Usage:

    SID Management:
        sid list                            List all installed SID chips and configurations
        sid add <id> <address> <6581|8580>  Install an additional SID chip
        sid remove <id>                     Remove SID chip by ID
        sid enable <id>                     Enable an installed SID chip
        sid disable <id>                    Disable an installed SID chip
        sid model <id> <6581|8580>          Change the model of an installed SID chip
        sid address <id> <address>          Change the base address of an installed SID chip
        sid volume <id> <0-100>             Set the mixer volume of an installed SID chip
        sid pan <id> <-100 to 100>          Set the stereo panning of an installed SID
        sid mute <id>                       Mute an installed SID chip
        sid unmute <id>                     Unmute an installed SID chip

    SID Inspection:
        sid all [id]                        Dump all SID registers and runtime state
        sid voice1 [id]                     Dump registers/state for Voice 1
        sid voice2 [id]                     Dump registers/state for Voice 2
        sid voice3 [id]                     Dump registers/state for Voice 3
        sid voices [id]                     Dump summary of all three voices
        sid filter [id]                     Dump filter and volume registers
        sid pot [id]                        Dump POTX/POTY values and conversion state
        sid cutoff [id]                     Show model-specific cutoff mapping table

    Audio Diagnostics:
        sid audio [id]                      Display audio buffer and underrun statistics
        sid audio reset [id]                Reset audio statistics and underrun counters

    General:
        sid help                            Show this help page

Description:
    The 'sid' command provides management, inspection, and diagnostic
    capabilities for the emulated SID sound chips.

    Up to eight SID chips may be installed simultaneously, including
    the primary SID located at $D400.

    The primary SID uses ID 0 and cannot be added, removed,
    or disabled. Additional SID chips use IDs 1 through 7.

    Additional SID chips can be enabled or disabled without
    removing their configurations. Disabling a SID temporarily
    deactivates the chip while preserving its assigned address,
    model, volume, panning, and mute settings.

    SID chips must be installed before they can be enabled,
    disabled, or removed.

    Supported SID Models:
        6581                                MOS6581
        8580                                MOS8580

    The model of any installed SID chip, including the primary
    SID (ID 0), can be changed at runtime without removing or
    reinstalling the chip.

    Model changes preserve the SID's assigned address, enabled
    state, volume, panning, and mute configuration.

    Supported SID Base Address Ranges:
        $D400-$D7E0                         Standard SID address space
        $DE00-$DEE0                         Expansion I/O 1
        $DF00-$DFE0                         Expansion I/O 2

    Additional SID addresses must be available and aligned to a
    32-byte register boundary.

    The base address of any installed secondary SID (IDs 1 through 7)
    can be changed at runtime without removing or reinstalling the chip.

    The primary SID (ID 0) is permanently mapped to $D400 and
    cannot be relocated.

    Address changes preserve the SID's model, enabled state,
    volume, panning, and mute configuration.

    Addresses already assigned to another installed SID chip
    cannot be reused.

    SID Volume Configuration:
        0                                   Silent output
        1-99                                Partial mixer volume
        100                                 Full mixer volume

    The mixer volume of any installed SID chip, including the
    primary SID (ID 0), can be adjusted at runtime.

    Volume is expressed as a percentage between 0 and 100,
    with 100 being the default.

    Setting the volume to 0 silences the SID's mixer output
    without disabling the chip or modifying its registers.

    Mixer volume is independent of the SID's internal volume
    register and does not affect its emulated hardware state.

    SID Stereo Panning Configuration:
        -100                                Full left channel
        -50                                 Partial left
        0                                   Center (default)
        50                                  Partial right
        100                                 Full right channel

    Stereo panning can be adjusted independently for any
    installed SID chip, including the primary SID (ID 0).

    Panning controls the position of the SID's audio output
    within the stereo sound field without modifying its
    emulated hardware state or internal registers.

    Multiple SID chips can be assigned different panning
    values to create a multi-SID stereo configuration.

        SID Mute Configuration:
        Muted                               Audio output silenced
        Unmuted                             Normal audio output (default)

    Any installed SID chip, including the primary SID (ID 0),
    can be muted or unmuted at runtime.

    Muting a SID silences its mixer output without disabling
    the chip or interrupting its internal emulation.

    Muting preserves the SID's configured volume, panning,
    model, base address, and enabled state.

    Unmuting restores audio output according to the SID's
    existing mixer volume, panning, and enabled configuration.

    Unlike disabling a SID, muting an enabled SID allows it
    to continue processing clock cycles and register accesses.

    SID Inspection and Audio Diagnostics:

    Inspection and audio diagnostic commands support an optional
    SID ID between 0 and 7.

    When no SID ID is specified, the command targets the primary
    SID (ID 0).

    Any installed SID chip can be inspected, regardless of its
    enabled or muted state.

    Audio statistics are maintained independently for each SID.
    Resetting audio statistics for one SID does not reset the
    statistics of other installed SID chips.

    Audio diagnostic operations are synchronized with the SDL
    audio callback to ensure safe and consistent access to
    audio statistics.

    Resetting audio statistics does not clear audio buffers
    or modify the SID's emulated hardware state.

Examples:

     SID Management:
        sid list                            Display installed SID configurations
        sid add 1 D420 8580                 Install a secondary MOS8580 SID
        sid add 2 D440 6581                 Install an additional MOS6581 SID
        sid remove 1                        Remove SID chip with ID 1
        sid enable 2                        Enable SID chip with ID 2
        sid disable 2                       Disable SID chip with ID 2
        sid model 0 8580                    Change primary SID to MOS8580
        sid model 0 6581                    Change primary SID to MOS6581
        sid model 2 8580                    Change SID 2 to MOS8580
        sid address 2 D460                  Relocate SID 2 to $D460
        sid address 2 DE00                  Relocate SID 2 to expansion I/O 1
        sid address 2 DF00                  Relocate SID 2 to expansion I/O 2
        sid volume 0 100                    Set primary SID to full volume
        sid volume 1 75                     Set SID 1 volume to 75%
        sid volume 2 50                     Set SID 2 volume to 50%
        sid volume 2 0                      Silence SID 2 mixer output
        sid pan 0 -100                      Pan primary SID fully left
        sid pan 1 100                       Pan SID 1 fully right
        sid pan 2 0                         Center SID 2 audio output
        sid pan 1 -50                       Pan SID 1 partially left
        sid pan 2 50                        Pan SID 2 partially right
        sid mute 0                          Mute the primary SID
        sid unmute 0                        Unmute the primary SID
        sid mute 1                          Mute SID 1 audio output
        sid unmute 1                        Restore SID 1 audio output

    SID Inspection:
        sid all                             Inspect primary SID registers
        sid all 1                           Inspect SID 1 registers
        sid voice1 1                        Inspect Voice 1 of SID 1
        sid voice2 2                        Inspect Voice 2 of SID 2
        sid voice3 1                        Inspect Voice 3 of SID 1
        sid voices 2                        Inspect all voices of SID 2
        sid filter 1                        Inspect SID 1 filter registers
        sid pot 0                           Inspect primary SID potentiometers
        sid cutoff 1                        Show SID 1 cutoff mapping table

    Audio Diagnostics:
        sid audio                           Display primary SID audio statistics
        sid audio 1                         Display SID 1 audio statistics
        sid audio 2                         Display SID 2 audio statistics
        sid audio reset                     Reset primary SID audio statistics
        sid audio reset 1                   Reset SID 1 audio statistics
        sid audio reset 2                   Reset SID 2 audio statistics
)";
}

void SIDCommand::execute(MLMonitor& mon, const std::vector<std::string>& args)
{
    if (args.size() < 2 || isHelp(args[1]))
    {
        std::cout << help();
        return;
    }

    MLMonitorBackend* backend = mon.mlmonitorbackend();

    if (backend == nullptr)
    {
        std::cout << "Monitor backend is not attached.\n";
        return;
    }

    const std::string& subcmd = args[1];

    if (subcmd == "list")
    {
        std::cout << backend->dumpSIDList();
        return;
    }

    else if (subcmd == "add")
    {
        if (args.size() != 5)
        {
            std::cout << "Usage: sid add <id> <address> <6581|8580>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 1 || id > 7)
            {
                std::cout << "Error: ID must be between 1 and 7\n";
                return;
            }

            const uint16_t address = parseAddress(args[3]);

            SIDModel model;

            if (args[4] == "6581")
                model = SIDModel::MOS6581;
            else if (args[4] == "8580")
                model = SIDModel::MOS8580;
            else
            {
                std::cerr << "Error: Model must be 6581 or 8580\n";
                return;
            }

            if (!backend->addSID(static_cast<uint8_t>(id), address, model))
            {
                std::cout << "Error: Unable to add SID. Check ID, address, and installed SID count.\n";
                return;
            }

            std::cout << "SID " << id << " successfully added.\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid add <id> <address> <6581|8580>\n";
        }

        return;
    }

    else if (subcmd == "remove")
    {
        if (args.size() != 3)
        {
            std::cout << "Usage: sid remove <id>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 1 || id > 7)
            {
                std::cout << "Error: ID must be between 1 and 7\n";
                return;
            }

            if (!backend->removeSID(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: Unable to remove SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << " successfully removed.\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid remove <id>\n";
        }

        return;
    }

    else if (subcmd == "enable" || subcmd == "disable")
    {
        if (args.size() != 3)
        {
            std::cout << "Usage: sid " << subcmd << " <id>\n";
            return;
        }
        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 1 || id > 7)
            {
                std::cout << "Error: ID must be between 1 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            const bool enabled = (subcmd == "enable");

            if (!backend->setSIDEnabled(static_cast<uint8_t>(id), enabled))
            {
                std::cerr << "Error: Unable to " << subcmd << " SID with id: " << id << "\n";
                return;
            }

            std::cout << "SID " << id << (enabled ? " enabled" : " disabled") << " successfully.\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid " << subcmd << " <id>\n";
        }

        return;
    }

    else if (subcmd == "model")
    {
        if (args.size() != 4)
        {
            std::cout << "Usage: sid model <id> <6581|8580>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 0 || id > 7)
            {
                std::cout << "Error: ID must be between 0 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            if (args[3] != "6581" && args[3] != "8580")
            {
                std::cout << "Error: Model must be either 6581 or 8580\n";
                return;
            }

            const SIDModel model = (args[3] == "6581") ? SIDModel::MOS6581 : SIDModel::MOS8580;

            if (!backend->setSIDModel(static_cast<uint8_t>(id), model))
            {
                std::cerr << "Error: Unable to set model MOS" << args[3] << " on SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << " model successfully changed to MOS" << args[3] << ".\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid model <id> <6581|8580>\n";
        }

        return;
    }

    else if (subcmd == "address")
    {
        if (args.size() != 4)
        {
            std::cout << "Usage: sid address <id> <address>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 1 || id > 7)
            {
                std::cout << "Error: ID must be between 1 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            const uint16_t address = parseAddress(args[3]);

            if (!backend->setSIDAddress(static_cast<uint8_t>(id), address))
            {
                std::cerr << "Error: Unable to set address $" << hex4(address) << " on SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << " address successfully changed to $" << hex4(address) << ".\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid address <id> <address>\n";
        }

        return;
    }

    else if (subcmd == "volume")
    {
        if (args.size() != 4)
        {
            std::cout << "Usage: sid volume <id> <0-100>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 0 || id > 7)
            {
                std::cout << "Error: ID must be between 0 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            pos = 0;
            const int volume = std::stoi(args[3], &pos, 10);

            if (pos != args[3].size() || volume < 0 || volume > 100)
            {
                std::cerr << "Error: SID volume must be between 0 and 100\n";
                return;
            }

            if (!backend->setSIDVolume(static_cast<uint8_t>(id), static_cast<uint8_t>(volume)))
            {
                std::cerr << "Error: Unable to set volume to " << volume << "% on SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << " volume successfully changed to " << volume << "%.\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid volume <id> <0-100>\n";
        }

        return;
    }

    else if (subcmd == "pan")
    {
        if (args.size() != 4)
        {
            std::cout << "Usage: sid pan <id> <-100 to 100>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 0 || id > 7)
            {
                std::cout << "Error: ID must be between 0 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            pos = 0;
            const int panning = std::stoi(args[3], &pos, 10);

            if (pos != args[3].size() || panning < -100 || panning > 100)
            {
                std::cerr << "Error: SID panning must be between -100 and 100\n";
                return;
            }

            if (!backend->setSIDPanning(static_cast<uint8_t>(id), static_cast<int8_t>(panning)))
            {
                std::cerr << "Error: Unable to set panning to " << panning << " on SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << " panning successfully changed to " << panning << ".\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid pan <id> <-100 to 100>\n";
        }

        return;
    }

    else if (subcmd == "mute" || subcmd == "unmute")
    {
        if (args.size() != 3)
        {
            std::cout << "Usage: sid " << subcmd << " <id>\n";
            return;
        }

        try
        {
            std::size_t pos = 0;
            const int id = std::stoi(args[2], &pos, 10);

            if (pos != args[2].size() || id < 0 || id > 7)
            {
                std::cout << "Error: ID must be between 0 and 7\n";
                return;
            }

            if (!backend->isSIDInstalled(static_cast<uint8_t>(id)))
            {
                std::cout << "Error: SID " << id << " is not installed.\n";
                return;
            }

            const bool muted = (subcmd == "mute");

            if (!backend->setSIDMuted(static_cast<uint8_t>(id), muted))
            {
                std::cerr << "Error: Unable to " << subcmd << " SID " << id << ".\n";
                return;
            }

            std::cout << "SID " << id << (muted ? " muted" : " unmuted") << " successfully.\n";
        }
        catch (const std::exception&)
        {
            std::cout << "Error: Invalid SID arguments\n";
            std::cout << "Usage: sid " << subcmd << " <id>\n";
        }

        return;
    }

    else if (subcmd == "all" ||
         subcmd == "voice1" ||
         subcmd == "voice2" ||
         subcmd == "voice3" ||
         subcmd == "voices" ||
         subcmd == "filter" ||
         subcmd == "pot" ||
         subcmd == "cutoff")
    {
        if (args.size() > 3)
        {
            std::cout << "Usage: sid " << subcmd << " [id]\n";
            return;
        }

        // Default to the primary SID.
        uint8_t id = 0;

        if (args.size() == 3 && !parseSIDID(args[2], id))
        {
            std::cout << "Error: ID must be between 0 and 7\n";
            return;
        }

        if (!backend->isSIDInstalled(id))
        {
            std::cout << "Error: SID " << static_cast<int>(id)
                      << " is not installed.\n";
            return;
        }

        std::cout << "SID " << static_cast<int>(id) << " Inspection\n";
        std::cout << "----------------------------------------\n";

        if (subcmd == "all")
            std::cout << backend->dumpSIDRegs(id);
        else if (subcmd == "voice1")
            std::cout << backend->dumpSIDVoice1(id);
        else if (subcmd == "voice2")
            std::cout << backend->dumpSIDVoice2(id);
        else if (subcmd == "voice3")
            std::cout << backend->dumpSIDVoice3(id);
        else if (subcmd == "voices")
            std::cout << backend->dumpSIDVoices(id);
        else if (subcmd == "filter")
            std::cout << backend->dumpSIDFilter(id);
        else if (subcmd == "pot")
            std::cout << backend->dumpSIDPot(id);
        else if (subcmd == "cutoff")
            std::cout << backend->dumpSIDCutoffTable(id);

        return;
    }

    else if (subcmd == "audio")
    {
        uint8_t id = 0;
        bool reset = false;

        if (args.size() >= 3 && isHelp(args[2]))
        {
            std::cout << "Usage: sid audio [id]\n";
            std::cout << "       sid audio reset [id]\n";
            return;
        }

        if (args.size() >= 3 && args[2] == "reset")
            reset = true;

        const std::size_t idIndex = reset ? 3 : 2;

        if (args.size() > idIndex + 1)
        {
            std::cout << "Usage: sid audio [id]\n";
            std::cout << "       sid audio reset [id]\n";
            return;
        }

        if (args.size() > idIndex && !parseSIDID(args[idIndex], id))
        {
            std::cout << "Error: ID must be between 0 and 7\n";
            return;
        }

        if (!backend->isSIDInstalled(id))
        {
            std::cout << "Error: SID " << static_cast<int>(id)
                      << " is not installed.\n";
            return;
        }

        if (reset)
        {
            if (!backend->resetSIDAudioStats(id))
            {
                std::cerr << "Error: Unable to reset SID "
                          << static_cast<int>(id)
                          << " audio stats.\n";
                return;
            }

            std::cout << "SID " << static_cast<int>(id)
                      << " audio stats reset successfully.\n";
            return;
        }

        std::cout << "SID " << static_cast<int>(id) << " Audio Diagnostics\n";
        std::cout << "----------------------------------------\n";
        std::cout << backend->dumpSIDAudio(id);
        return;
    }

    std::cout << "Unknown SID subcommand: " << subcmd << "\n";
    std::cout << "Try: sid help\n";
}

bool SIDCommand::parseSIDID(const std::string& arg, uint8_t& id) const
{
    try
    {
        std::size_t pos = 0;
        const int value = std::stoi(arg, &pos, 10);

        if (pos != arg.size() || value < 0 || value > 7)
            return false;

        id = static_cast<uint8_t>(value);

        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}
