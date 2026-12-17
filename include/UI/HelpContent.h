// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef HELPCONTENT_H
#define HELPCONTENT_H

#include <vector>

namespace HelpContent
{
    struct Topic
    {
        const char* category;
        const char* title;
        const char* description;
        const char* instructions;
        const char* example;
        const char* notes;
    };

    inline const std::vector<Topic>& getTopics()
    {
        static const std::vector<Topic> topics =
        {
            {
                "General",
                "Getting Started",
                "Run classic Commodore 64 games, applications and BASIC programs.",
                "1. Wait for the blue READY. screen. The standard BASIC startup screen reports 38911 BASIC BYTES FREE.\n"
                "2. Choose System > PAL or NTSC according to the software's requirements.\n"
                "3. Use File > Load Program... for PRG/P00, File > Disk for disk images, File > Datasette for tapes, or File > Cartridge for CRT images.\n"
                "4. Follow the relevant loading instructions in this guide.\n"
                "5. Attach the required joystick or other input device using Input.\n"
                "6. Close the Help Center and return focus to the emulated screen.",
                "PRINT \"HELLO WORLD\"",
                "Type commands at READY. and press Return. A cartridge may start automatically; not every program is launched with RUN."
            },
            {
                "General",
                "BASIC Quick Reference",
                "Common commands for operating Commodore BASIC V2.",
                "RUN starts the BASIC program in memory. LIST displays its source. NEW clears the BASIC program. STOP interrupts many running BASIC programs. CONT resumes where possible. SYS transfers execution to a machine-language address specified by the software author.\n"
                "\n"
                "Numbered lines create a program; unnumbered commands execute immediately. BASIC uses decimal numbers by default.",
                "10 PRINT \"HELLO C64\"\n"
                "20 GOTO 10\n"
                "RUN",
                "Enter the numbered lines separately. Use RUN/STOP to interrupt the loop. NEW discards the current BASIC program."
            },
            {
                "General",
                "Loading Programs",
                "Load PRG and P00 files directly into emulated memory.",
                "1. Open File > Load Program... and select the file.\n"
                "2. Wait for the load operation to finish.\n"
                "3. If the program is not started automatically, use RUN for BASIC programs or the documented SYS address for machine-language programs.\n"
                "4. For software that requires a cartridge to remain attached, use File > Load Program with Cartridge... instead.",
                "LIST\n"
                "RUN",
                "A PRG contains a load address, not necessarily an execution address. Do not guess a SYS address. Loading another program can overwrite work in memory."
            },
            {
                "Storage",
                "Disk Drives",
                "Choose an emulated drive and mount an appropriate disk image.",
                "Open File > Disk, select Drive 8 through 11, then Insert Disk Image... and a compatible model.\n"
                "\n"
                "1541: D64, G64, NIB.\n"
                "1571: D64, D71, G64, G71, NIB.\n"
                "1581: D81.\n"
                "2031: D64, G64, NIB (IEEE-488).\n"
                "4040: D64 (IEEE-488, two mechanisms).\n"
                "\n"
                "Use the drive indicators to observe activity. Eject Disk removes media; Detach Drive removes the drive itself. Reset Drive restarts the drive hardware.",
                "LOAD\"$\",8\n"
                "LIST",
                "The example uses device 8. For another device, change the number. IEEE-488 drives require a compatible interface cartridge; availability depends on the current configuration."
            },
            {
                "Storage",
                "Disk Image Formats",
                "Select a file format compatible with the drive and software.",
                "D64: sector-based 1541-style image; common for games and applications.\n"
                "D71: double-sided 1571 image.\n"
                "D81: 1581 3.5-inch disk image.\n"
                "G64: raw GCR tracks, useful for some copy-protected software.\n"
                "G71: double-sided raw GCR tracks.\n"
                "NIB: raw nibble image; currently read-only.\n"
                "\n"
                "Use File > Disk > Drive 8-11 > Insert Disk Image... to see available model/format combinations.",
                "",
                "A sector-based image cannot represent every physical disk protection scheme. Keep a backup of writable originals. Renaming a file extension does not convert its format."
            },
            {
                "Storage",
                "Loading from Disk",
                "Browse a directory and start a program using BASIC.",
                "1. Mount a disk in the appropriate drive.\n"
                "2. At READY., enter LOAD\"$\",8 and then LIST to display its directory.\n"
                "3. Choose the program name, or use * for the first matching program.\n"
                "4. Use LOAD\"NAME\",8,1 when the program needs its recorded load address; use LOAD\"NAME\",8 for normal BASIC relocation.\n"
                "5. After loading completes, enter RUN if required.",
                "LOAD\"$\",8\n"
                "LIST\n"
                "\n"
                "LOAD\"*\",8,1\n"
                "RUN",
                "Examples are alternative steps, not a script to paste blindly. Loading a directory replaces the BASIC program in memory. Multi-disk games may prompt you to swap images; do not reset unless instructed."
            },
            {
                "Storage",
                "Saving to Disk",
                "Create a writable disk image and save BASIC programs.",
                "Use File > Disk > Drive 8-11 > Create Blank Disk to create an image in an available format. Mount it if necessary. If it is not formatted, initialize it using the drive's DOS command before saving.\n"
                "\n"
                "SAVE writes the BASIC program in memory. To verify a saved program, use VERIFY with the same name and device. Wait for drive activity to finish before ejecting.",
                "SAVE\"MYPROGRAM\",8\n"
                "VERIFY\"MYPROGRAM\",8",
                "Use a new disposable image for experiments. Existing disk files may be overwritten by explicit replacement or formatting commands. A save state is not a substitute for saving a BASIC file."
            },
            {
                "Storage",
                "Disk Status and Errors",
                "Read the drive DOS error channel to diagnose loading or saving problems.",
                "If a disk operation fails, open logical file 15 on the drive's command channel. Read the status number, message, track and sector, then close the channel.\n"
                "\n"
                "00 means OK. Other codes can indicate missing files, write protection or read errors. A flashing activity/error indicator can accompany a DOS error.",
                "OPEN 15,8,15\n"
                "INPUT#15,E,M$,T,S\n"
                "PRINT E;M$;T;S\n"
                "CLOSE 15",
                "Run at READY. with the drive attached. Device 8 is assumed. Avoid formatting an existing disk as a troubleshooting step."
            },
            {
                "Storage",
                "Datasette TAP and DMP",
                "Use pulse-based tape images with the emulated cassette controls.",
                "1. Choose File > Datasette > Insert DMP/TAP image... and select the tape.\n"
                "2. At READY., enter LOAD and press Return.\n"
                "3. When prompted to press PLAY, use File > Datasette > Cassette Control > Play or Alt+P.\n"
                "4. Wait until the program loads, then enter RUN if necessary.\n"
                "\n"
                "Alt+S stops, Alt+R rewinds, Alt+F skips approximately five seconds and Alt+E ejects.",
                "LOAD\n"
                "RUN",
                "Tape loading takes emulated time. Do not skip forward during a loader unless the software requires it. Use the intended PAL/NTSC standard."
            },
            {
                "Storage",
                "T64 Program Archives",
                "Choose a program entry in a T64 archive.",
                "Use File > Datasette > Load T64 image... to open an archive. If multiple entries are available, use File > Datasette > T64 Entries to choose the desired program.\n"
                "\n"
                "T64 stores program data rather than a recording of cassette pulses; it is handled differently from TAP/DMP.",
                "",
                "Follow the selected program's startup instructions if it does not run automatically."
            },
            {
                "Storage",
                "Cartridges",
                "Attach CRT images and operate cartridge-specific controls.",
                "Select File > Cartridge > Insert Cartridge image... and choose a CRT file. The cartridge can change memory mapping, startup behavior and available BASIC commands.\n"
                "\n"
                "System > Cartridge exposes buttons and switches when the attached mapper supports them. Use File > Cartridge > Eject Cartridge... to remove it.",
                "",
                "Save work before inserting or ejecting a cartridge. Not every CRT hardware type or revision is guaranteed compatible. An IEEE-488 cartridge may be required for attached parallel drives."
            },
            {
                "Storage",
                "IDE64 Storage",
                "Manage storage images for an IDE64 cartridge.",
                "1. Attach a supported IDE64 cartridge and boot compatible firmware.\n"
                "2. Open System > Cartridge > IDE64, then select a storage device.\n"
                "3. Choose Load Image..., Load Image Read-only..., or Create Blank Image....\n"
                "4. Use Save Image to persist writable changes and Eject Image to remove the device image.\n"
                "\n"
                "Use the IDE64 firmware's own disk commands to access or initialize the image.",
                "",
                "Prefer read-only mode for original images. Creating a blank image does not necessarily initialize its filesystem. Save changes and keep backups before removing storage."
            },
            {
                "Input",
                "Keyboard",
                "Operate the C64 using the host keyboard.",
                "Letters, numbers and supported punctuation map to the emulated keyboard matrix. Arrow keys provide cursor movement; even-numbered function keys use shifted C64 function-key behavior.\n"
                "\n"
                "Click the emulated display to return keyboard focus after using menus or help. Emulator hotkeys take precedence over some C64 input combinations.",
                "",
                "If keys appear stuck, release all host keys and restore focus. Some PC punctuation positions differ from a physical C64 keyboard."
            },
            {
                "Input",
                "Joysticks and Gamepads",
                "Configure joystick input for games.",
                "Use Input > Joystick 1 Attached or Joystick 2 Attached to enable the appropriate port. Many games use Port 2 by default.\n"
                "\n"
                "Connect a host gamepad and select Input > Assign Pad1 -> Port 1/2 or Assign Pad2 -> Port 1/2. Use Swap Port 1/2 Pads to exchange assignments, or Clear Port 1/2 Pad to remove an assignment.",
                "Alt+J+1 - Toggle joystick 1\n"
                "Alt+J+2 - Toggle joystick 2",
                "Hold Alt and J, then press the port number. If a game does not respond, try the other port and check for conflicting control-port devices."
            },
            {
                "Input",
                "Commodore 1351 Mouse",
                "Use a mouse in compatible C64 applications.",
                "Open Input > Mouse (1351). Attach the mouse to Port 1 or Port 2, choose Active Mouse Port, and adjust Sensitivity.\n"
                "\n"
                "Press Ctrl+M to capture the host mouse. Press it again to release capture. Capture is released when the main window loses focus or the ML Monitor opens.",
                "Alt+M+1 - Toggle mouse port 1\n"
                "Alt+M+2 - Toggle mouse port 2\n"
                "Ctrl+M - Capture / release",
                "A 1351 mouse is not a joystick substitute. The application must support the device and selected port."
            },
            {
                "Input",
                "Paddles and Light Pen",
                "Attach additional control-port peripherals.",
                "Use Input > Paddles Port 1 Attached or Paddles Port 2 Attached for paddle-compatible software. Select Light Pen Port 1 Attached for light-pen applications.\n"
                "\n"
                "Use the compatible application's input settings and verify that the chosen port is not occupied by a conflicting device.",
                "",
                "Light-pen and paddle behavior depends on the software and screen/input configuration."
            },
            {
                "Peripherals",
                "RAM Expansion Unit",
                "Provide additional memory through a Commodore REU.",
                "Open Peripheral > REU. Select Commodore 1700 (128 KB), 1764 (256 KB), 1750 (512 KB), or a custom 1, 2, 4, 8 or 16 MB model.\n"
                "\n"
                "Select the capacity requested by the application or game. Choose Disabled to remove the expansion when it is not needed.\n"
                "\n"
                "The REU uses DMA to transfer data between C64 memory and expansion RAM.",
                "",
                "REU memory does not increase the BASIC BYTES FREE count. Save work before changing the configuration. Use the ML Monitor help reu command to discover diagnostics."
            },
            {
                "Peripherals",
                "MPS-803 Printer",
                "Print text and preview or export emulated paper.",
                "Open Peripheral > Printer > Attach MPS-803 and choose device 4 or 5. Make sure Online is enabled.\n"
                "\n"
                "Send output from compatible software or BASIC. Open Print Preview to inspect the paper and use the available export controls to save output as PNG or PDF.\n"
                "\n"
                "Reset Printer and Detach Printer may clear paper; export important output first.",
                "OPEN 1,4\n"
                "PRINT#1,\"HELLO WORLD\"\n"
                "CLOSE 1",
                "Example assumes device 4. Change the device number if using device 5. If no output appears, check Online and the logical file/device number."
            },
            {
                "Peripherals",
                "IEEE-488 Interface",
                "Use Commodore parallel-bus disk drives.",
                "Insert a compatible IEEE-488 interface cartridge. Open File > Disk and select an available drive number and compatible IEEE-488 model.\n"
                "\n"
                "The 2031 is a single-mechanism drive. The 4040 has two mechanisms; choose the intended mechanism when inserting or ejecting a disk.\n"
                "\n"
                "Use the interface firmware and drive DOS commands to access files.",
                "LOAD\"$\",8\n"
                "LIST",
                "The IEEE-488 bus is distinct from IEC. Menu availability depends on the attached interface and drive configuration. For a dual drive, use the appropriate DOS mechanism prefix when required."
            },
            {
                "Communications",
                "Virtual Modem",
                "Connect compatible C64 terminal software to TCP services.",
                "Open Peripheral > User Port > Attach Virtual Modem. Select a baud rate matching your terminal application. Configure the application for the corresponding serial interface.\n"
                "\n"
                "Type AT and press Return to check communication. The modem should answer OK. Dial a known TCP service using ATDThost:port (replace host and port with real values).\n"
                "\n"
                "A connection requires an accessible server; not every service speaks a compatible terminal protocol.",
                "AT\n"
                "ATI\n"
                "ATDTexample.com:23",
                "The dial example is illustrative, not a guaranteed service. Plain TCP connections may be unencrypted. Do not send passwords or sensitive information over an untrusted connection."
            },
            {
                "Communications",
                "Modem AT Commands",
                "Reference for supported virtual modem commands.",
                "AT: connection-independent command test.\n"
                "ATI or ATI0: modem identification.\n"
                "ATE0 / ATE1: local command echo off/on.\n"
                "ATDT or ATDP followed by host:port: dial a TCP endpoint.\n"
                "ATH or ATH0: disconnect in command mode.\n"
                "ATM0 through ATM3: accepted speaker settings with no TCP effect.\n"
                "ATT / ATP: accepted tone/pulse selection with no TCP effect.",
                "AT\n"
                "ATE0\n"
                "ATI\n"
                "ATE1",
                "Commands are entered in terminal software, not at the C64 BASIC prompt. These are implemented commands, not a complete Hayes modem specification."
            },
            {
                "Communications",
                "SwiftLink and Turbo232",
                "Configure high-speed serial expansion interfaces.",
                "Open Peripheral > SwiftLink or Peripheral > Turbo232. Enable the required device and select Base Address ($DE00 or $DF00) to match your terminal software. Attach Virtual Modem from that interface's submenu when needed.\n"
                "\n"
                "If an option is disabled, check the current expansion configuration. Avoid overlapping I/O addresses with other cartridges or expansion devices.",
                "",
                "Select the hardware and address supported by the application. A modem attached to one interface is not automatically available through another."
            },
            {
                "Audio and Video",
                "SID Audio",
                "Configure sound chip models and multi-SID playback.",
                "Open Audio > Manage SID Chips. Select the desired MOS 6581 or MOS 8580 model using the available chip configuration controls.\n"
                "\n"
                "For multi-SID music or software, use Add SID Chip and select the appropriate model and address. Match the software's expected SID mapping; adding chips alone does not create stereo audio for ordinary single-SID software.",
                "",
                "The two SID models have different analog characteristics. If sound is distorted or absent, check host output, emulator pause state and SID configuration."
            },
            {
                "Audio and Video",
                "PAL and NTSC",
                "Select the timing standard used by the emulated C64.",
                "Choose System > PAL or System > NTSC. PAL generally uses approximately 50 frames per second and NTSC approximately 60.\n"
                "\n"
                "The standard affects CPU, video and audio timing. Demos, raster effects, music and fast loaders can be sensitive to these differences.",
                "",
                "Use the standard intended by the program. Save work before changing modes or resetting. A PAL-only demo may not run correctly in NTSC."
            },
            {
                "System",
                "Save States",
                "Capture an emulation session for later restoration.",
                "Use System > Save Emulator State to File... or Ctrl+S. Choose a destination and keep the save file together with any referenced media.\n"
                "\n"
                "Use System > Load Emulator State from file... or Ctrl+L to restore it. Keep disk, tape, cartridge and storage paths accessible. Prefer states from a compatible emulator version.",
                "Ctrl+S - Save state\n"
                "Ctrl+L - Load state",
                "Save states are not standalone backups of all external media. Save important disk changes separately. Restoring a state can replace the current session."
            },
            {
                "System",
                "Reset and Pause",
                "Restart or suspend emulation.",
                "Warm Reset (Ctrl+W) restarts the emulated system without the full cold-reset initialization.\n"
                "Cold Reset (Ctrl+Shift+R) performs a more extensive reset and may discard memory contents.\n"
                "Pause/Resume (Ctrl+Space) suspends or resumes execution.\n"
                "Reset Drive is available separately in the disk menu.",
                "Ctrl+W\n"
                "Ctrl+Shift+R\n"
                "Ctrl+Space",
                "Save important work before resetting. A paused emulator will not execute BASIC commands or advance loading."
            },
            {
                "System",
                "Keyboard Shortcuts",
                "Quick reference for emulator actions.",
                "F12: toggle ML Monitor.\n"
                "Ctrl+S / Ctrl+L: save / load state.\n"
                "Ctrl+W: warm reset.\n"
                "Ctrl+Shift+R: cold reset.\n"
                "Ctrl+Space: pause / resume.\n"
                "Alt+J+1/2: joystick attachment.\n"
                "Alt+M+1/2: mouse attachment.\n"
                "Ctrl+M: mouse capture.\n"
                "Alt+P/S/R/F/E: tape play/stop/rewind/skip/eject.\n"
                "Alt+F4: quit.",
                "",
                "See Help > Keyboard Shortcuts for the separate shortcut reference. Close help and return focus to the C64 before entering BASIC commands."
            },
            {
                "Development",
                "ML Monitor",
                "Inspect the emulated machine using the built-in monitor.",
                "Press F12 to open the ML Monitor. Use help to list commands or help followed by a command name for detailed syntax.\n"
                "\n"
                "The monitor supports memory inspection, disassembly, assembly, breakpoints, watchpoints, stepping, traces and hardware diagnostics. Commands are entered in the monitor, not BASIC.",
                "help\n"
                "help m\n"
                "help d",
                "Opening the monitor pauses normal emulation. Editing memory or resuming execution can alter the current machine state; save work first."
            },
            {
                "Development",
                "Memory and Disassembly",
                "Inspect RAM and machine-language instructions.",
                "Use m followed by an address and optional count to display memory. Use d followed by an address and optional count to disassemble instructions.\n"
                "\n"
                "Common C64 addresses include $0400 (default screen RAM), $D020 (border color), $D021 (background color), $D400 (primary SID), $DC00 (CIA1) and $DD00 (CIA2). Memory mapping can affect the visible values.",
                "help m\n"
                "help d\n"
                "m 0400 16\n"
                "d C000 8",
                "Consult command help for number syntax and count units. These examples are intended for the monitor. A disassembly is only meaningful where machine code is present."
            },
            {
                "Development",
                "Hardware Diagnostics",
                "Discover monitor commands for hardware troubleshooting.",
                "Use help to locate commands for the CPU, CIA, VIC, SID, PLA, REU, drives, IEC, IEEE-488, printer, tape and serial expansions.\n"
                "\n"
                "Use help followed by the displayed command name to find supported subcommands. Capture diagnostic output before resetting a failing session.",
                "help\n"
                "help reu",
                "Some diagnostic commands may change hardware state or run tests. Read their command-specific help first."
            },
            {
                "Support",
                "Game Will Not Load",
                "Isolate loading and compatibility problems.",
                "1. Verify the file format and select a compatible drive or loader.\n"
                "2. Check the device number and whether media is mounted.\n"
                "3. For disks, try a directory listing and inspect the DOS error channel.\n"
                "4. For tape, verify playback and rewind position.\n"
                "5. Match the required PAL/NTSC mode and expansions (such as REU).\n"
                "6. Follow software-specific startup and disk-swap instructions.\n"
                "7. Try a fresh session with only necessary peripherals attached.",
                "LOAD\"$\",8\n"
                "LIST",
                "If a program still fails, record its filename, format, drive model, video mode, exact loading commands and the point of failure."
            },
            {
                "Support",
                "Common BASIC Errors",
                "Interpret common messages from Commodore BASIC.",
                "?DEVICE NOT PRESENT ERROR: verify drive attachment, bus and device number.\n"
                "?FILE NOT FOUND ERROR: check filename and disk directory.\n"
                "?LOAD ERROR: check media integrity and loader compatibility.\n"
                "?SYNTAX ERROR: verify punctuation and command syntax.\n"
                "?OUT OF MEMORY ERROR: check program size and available BASIC memory.\n"
                "?ILLEGAL QUANTITY ERROR: verify numeric argument ranges.",
                "",
                "BASIC errors do not necessarily indicate an emulator defect. Read the drive DOS status for additional disk-specific details."
            },
            {
                "Support",
                "Controls Not Responding",
                "Recover keyboard, joystick or mouse input.",
                "Confirm that emulation is running, close the ML Monitor and return focus to the C64 display. Verify the selected joystick port, gamepad assignment and peripheral attachment. Try the other joystick port if the software expects it.\n"
                "\n"
                "For the 1351 mouse, verify Active Mouse Port and capture using Ctrl+M.",
                "",
                "Release held keys before switching focus. If necessary, detach and reattach the relevant input device, then retry."
            },
            {
                "Support",
                "Audio or Video Issues",
                "Diagnose missing sound or incorrect graphics.",
                "Check host audio output and volume. Confirm that emulation is not paused and the expected SID chips are configured. For video issues, use the software's intended PAL or NTSC mode.\n"
                "\n"
                "If the issue only occurs in a particular game or demo, note the exact scene and whether it occurs after a fresh boot.",
                "",
                "Do not assume every visual glitch is caused by the host renderer; timing-sensitive software may expose emulation compatibility issues."
            },
            {
                "Support",
                "Reporting a Bug",
                "Provide enough information for a reproducible GitHub issue.",
                "Include emulator version (Help > About), operating system, PAL/NTSC mode, attached hardware, image format and drive model. Describe the expected behavior, actual behavior and exact reproduction steps.\n"
                "\n"
                "Include relevant monitor output or screenshots, and mention whether the issue occurs after a cold reset. Search existing issues before filing a new report.",
                "",
                "Project: github.com/cbroschard/Commodore-64-Emulator . Do not upload copyrighted ROMs, private data or software images without permission."
            }
        };

        return topics;
    }
}

#endif // HELPCONTENT_H
