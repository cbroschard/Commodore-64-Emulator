// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef UICOMMAND_H_INCLUDED
#define UICOMMAND_H_INCLUDED

#include <cstddef>
#include <cstdint>
#include <string>
#include "Common/REUModel.h"
#include "Common/ROMManager.h"

struct UiCommand
{
    enum class Type
    {
        ImportROM,
        RemoveROM,
        SaveState,
        LoadState,
        WarmReset,
        ColdReset,
        SetPAL,
        SetNTSC,
        TogglePause,

        AttachDisk,
        AttachPRG,
        AttachPRGWithCartridge,
        AttachCRT,
        AttachT64,
        AttachRawTape,

        SelectT64Entry,
        LoadT64Entry,

        AttachVirtualModem,
        DetachVirtualModem,

        EnableSwiftLink,
        DisableSwiftLink,
        SetSwiftLinkBaseAddress,

        AttachSwiftLinkVirtualModem,
        DetachSwiftLinkVirtualModem,

        EnableTurbo232,
        DisableTurbo232,
        SetTurbo232BaseAddress,

        AttachTurbo232VirtualModem,
        DetachTurbo232VirtualModem,

        SetRS232Baud,

        CreateBlankDisk,

        DetachDrive,
        ResetDrive,

        // Printer commands
        AttachMPS803,
        DetachPrinter,
        ResetPrinter,
        SetPrinterOnline,
        PrinterLineFeed,
        PrinterFormFeed,
        PrinterClearCurrentPage,
        PrinterClearAllPages,
        PrinterExportPNG,
        PrinterExportPDF,

        EjectDisk,
        EjectCRT,
        EjectTape,

        PressButton,
        SetCartSwitch,

        LoadIDE64Image,
        CreateIDE64Image,
        SaveIDE64Image,
        EjectIDE64Image,

        CassPlay,
        CassStop,
        CassRewind,
        CassFastForward,
        CassEject,

        AssignPad1ToPort1,
        AssignPad1ToPort2,
        AssignPad2ToPort1,
        AssignPad2ToPort2,
        ClearPort1Pad,
        ClearPort2Pad,
        SwapPortPads,
        ToggleJoy1,
        ToggleJoy2,

        ToggleLightPen,

        TogglePaddles1,
        TogglePaddles2,

        ToggleMouse1,
        ToggleMouse2,
        SetActiveMousePort,
        SetMouseSensitivity,

        SetSIDMuted,
        SetSIDVolume,
        SetSIDPanning,
        SetSIDEnabled,
        SetSIDModel,
        SetSIDAddress,
        AddSID,
        RemoveSID,

        SetREU,

        EnterMonitor,
        StepInstruction,
        Quit
    };

    enum class DriveType
    {
        None,
        D1541,
        D1571,
        D1581,
        D2031,
        D4040
    };

    int deviceNum                   = 8;
    DriveType driveType             = DriveType::D1541;

    // Physical disk mechanism within the selected drive.
    // 0 = first mechanism
    // 1 = second mechanism (4040)
    uint32_t mechanism              = 0;

    Type type;
    std::string path;

    ROMType romType = ROMType::BASIC;
    std::string romDirectory;

    bool replaceROM                 = false;

    uint32_t ide64DeviceIndex       = 0;
    uint32_t ide64Sectors           = 0;
    bool ide64ReadOnly              = false;

    uint32_t buttonIndex            = 0;
    uint32_t switchIndex            = 0;
    uint32_t switchPos              = 0;

    uint16_t swiftLinkBaseAddress   = 0xDE00;
    uint16_t turbo232BaseAddress    = 0xDE00;

    uint32_t rs232Baud              = 300;

    REUModel reuModel               = REUModel::None;

    size_t t64EntryIndex            = 0;

    // SID configuration
    uint8_t sidId                   = 0;
    bool sidMuted                   = false;
    uint8_t sidVolume               = 100;
    int8_t sidPanning               = 0;
    bool sidEnabled                 = true;
    bool sid8580                    = false;
    uint16_t sidBaseAddress         = 0xD400;

    // Mouse configuration
    int mousePort                   = 0;
    float mouseSensitivity          = 1.0f;

    // Printer configuration
    bool printerOnline              = true;
    std::size_t printerPageIndex    = 0;
};


#endif // UICOMMAND_H_INCLUDED
