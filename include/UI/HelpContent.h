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
                "1. Place commodore.cfg in the emulator's working directory and make sure it lists your C64 Kernal, BASIC and character ROM files. See Configuration File.\n"
                "2. Start the emulator and wait for the blue READY. screen. The standard BASIC startup screen reports 38911 BASIC BYTES FREE.\n"
                "3. Choose System > PAL or NTSC according to the software's requirements.\n"
                "4. Use File > Load Program... for PRG/P00, File > Disk for disk images, File > Datasette for tapes, or File > Cartridge for CRT images.\n"
                "5. Follow the relevant loading instructions in this guide.\n"
                "6. Attach the required joystick or other input device using Input.\n"
                "7. Close the Help Center and return focus to the emulated screen.",
                "PRINT \"HELLO WORLD\"",
                "Type commands at READY. and press Return. A cartridge may start automatically; not every program is launched with RUN. This emulator is in active alpha development, so some software may not behave correctly; see Reporting a Bug. Help > Keyboard Shortcuts lists every hotkey."
            },
            {
                "General",
                "Configuration File",
                "Tell the emulator where your ROM images are and set startup preferences in commodore.cfg.",
                "The emulator reads commodore.cfg from its working directory at startup. If the file is missing, contains an unknown option, or lacks a required option, the emulator prints an error and exits. Lines beginning with # are comments.\n"
                "\n"
                "Required:\n"
                "c64.Video.MODE - NTSC or PAL.\n"
                "c64.Kernal.ROM, c64.BASIC.ROM, c64.CHAR.ROM - full path and filename of each C64 ROM.\n"
                "\n"
                "Optional drive and printer ROMs. Add the entries for the hardware you plan to use; a model that needs several ROM files is only configured when all of its entries are present:\n"
                "1541.LO.ROM and 1541.HI.ROM.\n"
                "1571.ROM.\n"
                "1581.ROM.\n"
                "2031.LO.ROM and 2031.HI.ROM.\n"
                "4040.FDC.ROM, 4040.LO.ROM, 4040.HI.ROM1 and 4040.HI.ROM2.\n"
                "MPS803.ROM.\n"
                "\n"
                "Other optional settings:\n"
                "c64.SID.Model - 6581 or 8580 for the primary SID.\n"
                "c64.Joy1, c64.Joy2, c64.Paddles1, c64.Paddles2 - keyboard bindings. See Keyboard Joystick and Paddle Keys.",
                "c64.Video.MODE=PAL\n"
                "c64.Kernal.ROM=C:/C64/ROMs/kernal.bin\n"
                "c64.BASIC.ROM=C:/C64/ROMs/basic.bin\n"
                "c64.CHAR.ROM=C:/C64/ROMs/characters.bin\n"
                "1541.LO.ROM=C:/C64/ROMs/1541-c000.bin\n"
                "1541.HI.ROM=C:/C64/ROMs/1541-e000.bin\n"
                "c64.SID.Model=6581",
                "The file is read only at startup, so restart the emulator after editing it. The paths above are placeholders. Use ROM images you are legally entitled to use. SID chips added through Audio > Manage SID Chips are stored separately in sid.cfg."
            },
            {
                "General",
                "Command-Line Options",
                "Load media at startup or query the emulator from a terminal.",
                "Media is normally chosen from the menus, but these options load an image when the emulator starts:\n"
                "\n"
                "--cartridge <path> - cartridge image to load on boot.\n"
                "--tape <path> - TAP or T64 tape image.\n"
                "--program <path> - PRG or P00 program.\n"
                "--help - print the option list.\n"
                "--version - print version information and exit.\n"
                "\n"
                "commodore.cfg must still be present in the working directory.",
                "--program \"C:/C64/Games/demo.prg\"\n"
                "--cartridge \"C:/C64/Carts/game.crt\"\n"
                "--version",
                "Quote paths that contain spaces. Options may change during alpha development; run with --help to confirm what your build supports."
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
                "Use File > Disk > Drive 8-11 > Create Blank Disk to create a blank image: D64 for 1541, 2031 and 4040 drives, D71 for the 1571 and D81 for the 1581. Mount it if necessary. If it is not formatted, initialize it using the drive's DOS command before saving.\n"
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
                "Select File > Cartridge > Insert Cartridge image... and choose a CRT file. The mapper is selected automatically from the CRT header. The cartridge can change memory mapping, startup behavior and available BASIC commands.\n"
                "\n"
                "System > Cartridge exposes buttons and switches when the attached mapper supports them, such as freezer buttons. Use File > Cartridge > Eject Cartridge... to remove it. To load a PRG while a cartridge stays attached, use File > Load Program with Cartridge....\n"
                "\n"
                "Supported mapper families include generic 8K, 16K and Ultimax, Action Replay, Final Cartridge, KCS Power, Ocean, Magic Desk, EasyFlash, Retro Replay, Super Snapshot, Epyx FastLoad, Super Zaxxon, IDE64, GMOD2, C64 Game System, Simons' BASIC, Expert, COMAL 80, Structured BASIC, Warp Speed, Freeze Frame, REX Utility, Dinamic, Ross, Westermann, Mikro Assembler and the IEEE-488 interface. The list is not exhaustive.",
                "cart info\n"
                "cart banks\n"
                "cart map",
                "The examples are ML Monitor commands for inspecting the attached cartridge. Save work before inserting or ejecting a cartridge. A supported mapper does not guarantee every title or hardware revision works. An IEEE-488 cartridge may be required for attached parallel drives."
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
                "Connect a host gamepad and select Input > Assign Pad1 -> Port 1/2 or Assign Pad2 -> Port 1/2. Use Swap Port 1/2 Pads to exchange assignments, or Clear Port 1/2 Pad to remove an assignment.\n"
                "\n"
                "Without an assigned gamepad, an attached joystick is controlled from the keyboard. See Keyboard Joystick and Paddle Keys.",
                "Alt+J+1 - Toggle joystick 1\n"
                "Alt+J+2 - Toggle joystick 2",
                "Hold Alt and J, then press the port number. If a game does not respond, try the other port and check for conflicting control-port devices."
            },
            {
                "Input",
                "Keyboard Joystick and Paddle Keys",
                "Play with the host keyboard and change which keys are used.",
                "When a joystick or paddles are attached to a port and no gamepad is assigned to it, the keyboard controls the device. Default keys:\n"
                "\n"
                "Joystick 1: W, S, A, D for up, down, left, right; Space for fire.\n"
                "Joystick 2: arrow keys; Return for fire.\n"
                "Paddles 1: Left and Right (X axis), Up and Down (Y axis), Space (button X), Right Ctrl (button Y).\n"
                "Paddles 2: A and D (X axis), W and S (Y axis), F (button X), G (button Y).\n"
                "\n"
                "To change them, set c64.Joy1, c64.Joy2, c64.Paddles1 or c64.Paddles2 in commodore.cfg using SDL key names separated by commas.\n"
                "Joystick order: Up,Down,Left,Right,Fire.\n"
                "Paddle order: DecreaseX,IncreaseX,DecreaseY,IncreaseY,ButtonX,ButtonY.",
                "c64.Joy1=W,S,A,D,Space\n"
                "c64.Joy2=Up,Down,Left,Right,Return\n"
                "c64.Paddles1=Left,Right,Up,Down,Space,Right Ctrl",
                "While a joystick is attached without a gamepad, its mapped keys act as joystick controls instead of typing on the C64 keyboard. Detach the joystick (Alt+J+1 or Alt+J+2) before typing. A joystick needs exactly 5 keys and paddles exactly 6; an invalid key name stops the emulator at startup. Restart after editing commodore.cfg."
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
                "Paddles",
                "Attach paddles to a control port.",
                "Use Input > Paddles Port 1 Attached or Paddles Port 2 Attached for paddle-compatible software.\n"
                "\n"
                "Paddles are driven from the keyboard using the c64.Paddles1 and c64.Paddles2 mappings. See Keyboard Joystick and Paddle Keys.\n"
                "\n"
                "Verify that the chosen port is not occupied by a conflicting device.",
                "",
                "Paddle behavior depends on the software and the selected port."
            },
            {
                "Input",
                "Light Pen",
                "Use the host mouse as a light pen on Control Port 1.",
                "1. Select Input > Light Pen Port 1 Attached. The light pen is available on Control Port 1 only.\n"
                "2. Move the host mouse over the emulated screen to aim the pen.\n"
                "3. Hold the left mouse button to trigger the pen and release it to lift the pen.\n"
                "\n"
                "The pointer position is converted to VIC-II raster coordinates and latched with cycle-level timing. The pen is released automatically when emulation is paused, the ML Monitor is open or the window loses focus.\n"
                "\n"
                "For diagnostics, the ML Monitor lightpen command can attach, detach, position and press the pen without using the mouse.",
                "lightpen attach\n"
                "lightpen pos 240 150\n"
                "lightpen press\n"
                "lightpen status\n"
                "lightpen release\n"
                "lightpen detach",
                "The examples are ML Monitor commands. Only software written for a light pen responds. Light-pen timing is still being refined during alpha development."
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
                "Open Audio > Manage SID Chips. The menu lists the installed chips (up to 8). The primary SID (SID 0) is always present at $D400 and cannot be removed or moved.\n"
                "\n"
                "For each chip you can set the Model (MOS6581 or MOS8580), Enabled, Volume (0-100%), Panning (-100 left to 100 right) and Muted. Secondary chips also have an Address and a Remove SID button.\n"
                "\n"
                "To install another chip, choose Add SID Chip, pick a free address and model, then click Add SID. Secondary addresses are available in steps of $20 from $D420 to $D7E0, $DE00 to $DEE0 and $DF00 to $DFE0. Use the address and model the software expects.\n"
                "\n"
                "The SID setup is saved to sid.cfg on normal shutdown and loaded at the next startup. c64.SID.Model in commodore.cfg sets the default primary model.",
                "sid list\n"
                "sid add 1 D420 8580\n"
                "sid volume 1 80\n"
                "sid pan 1 -50\n"
                "sid mute 1",
                "The examples are ML Monitor commands. Extra chips only produce sound when software writes to their addresses; panning and volume change how chips are mixed. Addresses from $DE00 to $DFE0 share the I/O expansion area with cartridges, SwiftLink and Turbo232. The two SID models have different analog characteristics. If sound is distorted or absent, check host output, the pause state, each chip's Enabled, Muted and Volume settings, and the sid audio monitor command."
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
                "Reset Drive is available separately in the disk menu.\n"
                "\n"
                "The ML Monitor reset warm and reset cold commands do the same as the warm and cold resets.",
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
                "Commands are entered in the monitor, not BASIC. They fall into groups:\n"
                "Memory: m, e, ed, a, d, exportdisasm. See Memory and Disassembly.\n"
                "Execution: g, t, n, bp, watch, history, trace, reset. See Breakpoints, Watchpoints and Stepping.\n"
                "Hardware: cpu, vic, cia, sid, pla, openbus, irq, cart, reu, drive, iec, ieee488bus, printer, userport, swiftlink, turbo232, mouse, lightpen, tape. See Hardware Diagnostics.\n"
                "Performance: perf. See Performance and Audio Diagnostics.\n"
                "\n"
                "Use g to start execution again.",
                "help\n"
                "help m\n"
                "help bp\n"
                "help sid",
                "Opening the monitor pauses normal emulation. Editing memory or resuming execution can alter the current machine state; save work first. Command names and syntax can change during alpha development, so help is the authoritative reference."
            },
            {
                "Development",
                "Memory and Disassembly",
                "Inspect and edit RAM and machine-language instructions.",
                "m <addr> [count] displays memory (count is in bytes and defaults to 16). d [addr] [count] disassembles instructions.\n"
                "\n"
                "e <addr> <value> edits memory through the normal bus. ed <addr> <byte> writes RAM directly, bypassing the bus and PLA. a <addr> [mnemonic] assembles 6502 instructions into memory. exportdisasm <addr> <count|endaddr> <file> saves a disassembly to a file.\n"
                "\n"
                "Write addresses as $C000 or 0xC000. A number without a prefix is read as decimal unless it contains the letters A-F, so use $0400 and not 0400 for screen RAM.\n"
                "\n"
                "Common C64 addresses include $0400 (default screen RAM), $D020 (border color), $D021 (background color), $D400 (primary SID), $DC00 (CIA1) and $DD00 (CIA2). Memory mapping can affect the visible values.",
                "help m\n"
                "m $0400 16\n"
                "d $C000 8\n"
                "e $D020 2\n"
                "exportdisasm $C000 64 c000.txt",
                "These examples are for the monitor. m $0400 16 shows 16 bytes of screen RAM; m 0400 would read decimal 400 ($0190). A disassembly is only meaningful where machine code is present. Editing memory changes the running machine, and e $D020 2 turns the border red."
            },
            {
                "Development",
                "Breakpoints, Watchpoints and Stepping",
                "Control execution and stop on addresses or memory accesses.",
                "bp <address> sets a breakpoint. bp list shows active breakpoints. bp clear <address> removes one and bp clear all removes every breakpoint.\n"
                "\n"
                "watch sets watchpoints: watch [read|write|both] <addr|start-end>. A bare address watches writes. watch list shows them all.\n"
                "\n"
                "t steps one CPU instruction, n steps over a subroutine and g [addr] starts execution, optionally from an address.\n"
                "\n"
                "history shows recently executed instructions (history on, off, clear, status and a count are also available). trace on or off controls component tracing; trace cats, trace dump and trace file <path> help review the output.\n"
                "\n"
                "reset warm or reset cold resets the computer from the monitor.",
                "bp $E000\n"
                "bp list\n"
                "watch write $D020\n"
                "watch both $0400-$07E7\n"
                "t\n"
                "n\n"
                "g",
                "Run these in the monitor. Use help followed by the command name for every subcommand. Tracing can produce a large amount of output; write it to a file for long sessions."
            },
            {
                "Development",
                "Hardware Diagnostics",
                "Inspect chip, bus and peripheral state from the monitor.",
                "Type help in the monitor for the full list or help <command> for details. Hardware commands include:\n"
                "\n"
                "cpu - registers, irq, cycles, stack, jam, micro, busarb.\n"
                "vic - VIC-II state (use vic help).\n"
                "cia <1|2> - all, regs, ports, timers, tod, icr, serial.\n"
                "sid - chips, registers and audio statistics.\n"
                "pla and openbus - memory decoding and the data-bus latch.\n"
                "irq - interrupt sources and line behavior.\n"
                "cart, reu, drive, iec, ieee488bus - cartridge, expansion and storage buses.\n"
                "printer - status, ROM, paper and received data.\n"
                "userport, swiftlink, turbo232 - user port and RS-232 state. userport rs232 test runs loopback self-tests.\n"
                "mouse, lightpen, tape - input and media state.\n"
                "\n"
                "Capture diagnostic output before resetting a failing session.",
                "cpu regs\n"
                "vic all\n"
                "cia 1 all\n"
                "cia 2 timers\n"
                "ieee488bus status\n"
                "printer paper\n"
                "userport rs232 test",
                "Some diagnostic commands change hardware state or run tests. Read their command-specific help first."
            },
            {
                "Development",
                "Performance and Audio Diagnostics",
                "Measure emulation speed and diagnose audio underruns.",
                "perf displays runtime statistics such as emulation time, completed frames, executed cycles and audio buffer information. perf reset clears them.\n"
                "\n"
                "perf profile displays component profiling results. perf profile start and perf profile stop turn sampling on and off, and perf profile reset clears the data.\n"
                "\n"
                "sid audio [id] shows audio buffer and underrun statistics. sid audio reset [id] clears the counters.\n"
                "\n"
                "Reproduce the problem first, then capture the output so it can be included in a bug report.",
                "perf\n"
                "perf profile start\n"
                "perf profile\n"
                "perf profile stop\n"
                "sid audio",
                "Profiling may add overhead, so stop it when you are done. Results depend on the host system and are meant for diagnosing problems, not for benchmarking."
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
                "Emulator Will Not Start",
                "Resolve startup errors caused by the configuration file or ROMs.",
                "Startup errors are printed to the console or terminal window.\n"
                "\n"
                "1. \"Unable to open configuration file commodore.cfg\": start the emulator from the folder that contains the file.\n"
                "2. \"Unknown option\": remove or correct the misspelled entry in commodore.cfg.\n"
                "3. A required-option error: add c64.Video.MODE, c64.Kernal.ROM, c64.BASIC.ROM or c64.CHAR.ROM.\n"
                "4. \"Invalid key name\": check the key names in c64.Joy1, c64.Joy2, c64.Paddles1 or c64.Paddles2. Joysticks need 5 keys and paddles need 6.\n"
                "5. ROM problems: confirm the paths and filenames point to valid ROM images.\n"
                "6. A drive model that cannot be used: confirm every ROM entry for that drive is listed.",
                "",
                "See Configuration File for every option. If the emulator still fails to start, include the exact console message when reporting the problem."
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
                "Check host audio output and volume. Confirm that emulation is not paused and that each SID chip in Audio > Manage SID Chips is Enabled, not Muted and has a suitable Volume. For video issues, use the software's intended PAL or NTSC mode.\n"
                "\n"
                "If the issue only occurs in a particular game or demo, note the exact scene and whether it occurs after a fresh boot.\n"
                "\n"
                "For crackling or dropouts, open the ML Monitor and use sid audio to check for buffer underruns and perf for runtime statistics. See Performance and Audio Diagnostics.",
                "sid audio\n"
                "perf",
                "Do not assume every visual glitch is caused by the host renderer; timing-sensitive software may expose emulation compatibility issues. The examples are ML Monitor commands."
            },
            {
                "Support",
                "Reporting a Bug",
                "Provide enough information for a reproducible GitHub issue.",
                "Include emulator version (Help > About), operating system, PAL/NTSC mode, attached hardware, image format and drive model. Describe the expected behavior, actual behavior and exact reproduction steps.\n"
                "\n"
                "Include relevant monitor output or screenshots, and mention whether the issue occurs after a cold reset. For audio problems add the sid audio and perf output and your SID setup; for input problems add the attached devices and any c64.Joy or c64.Paddles settings. Search existing issues before filing a new report.",
                "",
                "Project: github.com/cbroschard/Commodore-64-Emulator . Use GitHub Issues for reproducible bugs and GitHub Discussions for questions and compatibility results. Do not upload copyrighted ROMs, private data or software images without permission."
            }
        };

        return topics;
    }
}

#endif // HELPCONTENT_H
