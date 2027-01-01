# 🎮 CB64 — Commodore 64 Emulator

CB64 is an independent, hardware-focused Commodore 64 emulator written in modern C++ using **SDL3**, **SDL3_net**, and the **Dear ImGui docking branch**.

The project combines Commodore 64 emulation with an integrated machine-language monitor, detailed hardware diagnostics, and runtime performance profiling. It is designed for enthusiasts, software developers, and anyone interested in understanding how the C64 works at the hardware level.

**Development status:** Active alpha development · **Current development version:** [`v0.9.0.1-alpha`](include/Version.h) · **Status updated:** December 31, 2026

[Commit history](https://github.com/cbroschard/Commodore-64-Emulator/commits/main/) | [Issues](https://github.com/cbroschard/Commodore-64-Emulator/issues) | [Discussions](https://github.com/cbroschard/Commodore-64-Emulator/discussions)

## Getting Started

New to CB64? Read the [Getting Started Guide](docs/GETTING_STARTED.md) for installation, first-run firmware setup, configuration, updates and troubleshooting.

Visit [GitHub Releases](https://github.com/cbroschard/Commodore-64-Emulator/releases) for available downloads. Windows x64 distribution tooling supports two formats:

| Distribution | Description |
| --- | --- |
| Windows installer | Standard installation with Start menu shortcuts, optional desktop shortcut and uninstaller |
| Portable ZIP | Extract into a writable directory and run `Commodore.exe` without installation |

Packaged builds include the required runtime libraries; users do not need to install Code::Blocks, MinGW or development libraries. Proprietary Commodore firmware is not included. Clean-machine installation and upgrade validation are ongoing; not every development build is published as a release.

## First-run ROM setup

When required system firmware is missing or invalid, CB64 opens a graphical setup wizard before starting emulation.

| Required ROM | Size |
| --- | ---: |
| BASIC | 8 KiB |
| KERNAL | 8 KiB |
| Character generator | 4 KiB |

- Browse for individual ROM files or scan a folder containing legally obtained firmware.
- Validate firmware sizes and identify known revisions using SHA-256 checksums; unknown correctly sized firmware may be accepted.
- Install optional firmware for supported disk drives and printers.
- Review system and peripheral readiness before launching the emulator.
- Manage firmware through the integrated ROM Manager after setup.

Imported firmware is stored in the managed user ROM directory. Subsequent launches bypass the wizard when the required system ROMs are valid.

## Project goals

- **Hardware accuracy:** Model chip timing, memory decoding, bus activity, interrupts, and peripheral interactions rather than relying on software-specific workarounds.
- **Debuggability:** Expose internal machine state through an integrated ML Monitor, including CPU, VIC-II, SID, CIA, memory, cartridges, drives, and bus activity.
- **Measurable performance:** Provide instrumentation to identify emulation bottlenecks and audio timing problems without sacrificing hardware behavior.
- **Learning and preservation:** Explore and document the architecture of the Commodore 64 through an independent implementation.

This project is not intended to replace VICE. It offers a separate approach to emulator development with a particular emphasis on hardware visibility, diagnostics, and experimentation. Many programs and games are playable, but full hardware accuracy and compatibility have not yet been established.

## Recent development highlights

| Area | Recent advancements |
| --- | --- |
| First-run setup | Graphical ROM wizard, individual imports, folder scanning, validation and device readiness summaries |
| ROM management | Managed firmware storage, known-ROM identification and in-emulator ROM Manager |
| Windows distribution | Versioned packages, portable ZIP generation, Inno Setup installer and portable-directory protection |
| Application identity | CB64 executable, installer and SDL window icons; shared version definitions and Windows executable metadata |
| Application paths | Installed and portable modes, persistent configuration and application logging |
| Multi-SID | Multiple SID instances, configurable address mapping, stereo mixing, independent chip controls |
| Audio | Synchronized sample consumption, coordinated underrun and overflow handling, timing recovery |
| Configuration | Automatic multi-SID configuration loading at startup and saving at shutdown |
| Peripheral buses | IEEE-488 bus signals, parallel data, devices and pending transitions |
| Printer | Status, ROM, printhead, IEC state, virtual paper and received data |
| User port | Device state, signal lines, RS-232 diagnostics and loopback self-tests |
| Performance | Runtime statistics, sampled component profiling, detailed VIC-II begin-cycle profiling |
| ML Monitor | Performance statistics and reset controls, per-SID management, audio diagnostics, improved command validation |
| Light pen | Control Port 1 attachment, hardware raster coordinates, subcycle sampling and scheduled trigger latency |
| Disk drives | 1581 IEC clock-release synchronization improvements for PAL fastloaders; improved IEC tracing |
| Save states | Multi-SID integration, light-pen state persistence, audio locking during load and rollback |
| Build infrastructure | CMake and Ninja support, C++23 Debug and Release presets, automatic runtime deployment and dual build-system packaging |

See the [commit history](https://github.com/cbroschard/Commodore-64-Emulator/commits/main/) for ongoing changes.

## Emulation features

### CPU and system bus

- MOS 6510 CPU emulation with instruction-level and micro-operation execution support
- IRQ, NMI, RDY, AEC, and CPU/VIC-II bus arbitration
- PLA-based memory decoding, open-bus behavior, and data-bus latching
- PAL and NTSC machine modes
- Warm and cold resets; save-state and load-state support

### VIC-II graphics

- Character and bitmap modes, standard and multicolor graphics, extended color mode
- Hardware sprites, expansion, multicolor sprites, and sprite collision handling
- Raster interrupts, badlines, border and display-window behavior
- CPU/VIC-II bus arbitration and ongoing cycle/pixel timing refinement
- Light-pen raster coordinate latching, Phi1/Phi2 subcycle sampling, frame rearming, and scheduled trigger latency
- Detailed begin-cycle performance profiling

### SID audio and multi-SID support

- MOS 6581 and MOS 8580 models, three voices per SID
- Triangle, sawtooth, pulse and noise waveforms; ADSR envelopes
- Pulse-width control, oscillator synchronization, ring modulation, filter routing and DAC-based sample playback
- PAL and NTSC audio timing
- Multiple SID chips with configurable base addresses and independent model selection
- Per-chip enable/disable, mute, volume and stereo panning
- Stereo mixing with gain normalization and synchronized multi-SID sample consumption
- Coordinated buffering, underrun/overflow handling and automatic audio timing recovery
- Synchronized audio operations during reset, configuration changes and save-state loading
- Automatic SID configuration persistence with temporary-file replacement when saving

SID analog filters, waveform interactions, envelope edge cases and sample playback remain areas of ongoing refinement.

### CIA and peripheral timing

- CIA 1 and CIA 2 register emulation, timers A/B, time-of-day clocks and interrupts
- Keyboard matrix, joystick ports and VIC-II bank selection
- IEC-related CIA behavior and serial-port inspection
- CIA1 PB4 light-pen input integration and subcycle falling-edge sampling

## Media and peripherals

### Cartridges

Supports `.CRT` images with automatic mapper selection. Implemented families include:

- Generic 8K, 16K and Ultimax
- Action Replay and Final Cartridge variants
- KCS Power Cartridge, Ocean, Magic Desk, EasyFlash, Retro Replay and Super Snapshot
- Epyx FastLoad, Super Zaxxon, IDE64, GMOD2 and C64 Game System
- Simons' BASIC, Expert Cartridge, COMAL 80, Structured BASIC and Warp Speed
- Dinamic, REX Utility, Ross, Westermann, Mikro Assembler, Freeze Frame variants, IEEE-488 interface and additional mapper types

Supported cartridge hardware may expose configurable switches, buttons, freezer functions, storage devices and bank-selection behavior through the UI or monitor. Mapper coverage does not imply every cartridge title or hardware revision is fully validated.

### Disk drives and storage buses

The emulator implements both Commodore IEC serial and IEEE-488 parallel peripheral buses.

| Bus | Drive model | Description |
| --- | --- | --- |
| IEC serial | Commodore 1541 | 5.25-inch single drive |
| IEC serial | Commodore 1571 | 5.25-inch double-sided drive |
| IEC serial | Commodore 1581 | 3.5-inch drive |
| IEEE-488 parallel | Commodore 2031 | 5.25-inch single drive |
| IEEE-488 parallel | Commodore 4040 | Dual 5.25-inch drive with separate mechanisms |

- IEEE-488 expansion cartridge mapper and parallel bus device integration
- Parallel data and handshake signal inspection, connected-device enumeration and pending bus transitions
- IEC drive diagnostics and timing investigation, including recent 1581 PAL fastloader clock-release synchronization and timestamped CIA port tracing
- Disk image format detection for `.D64`, `.D71`, `.D81`, `.G64` and `.NIB`; blank image creation for D64, D71 and D81

Format detection does not guarantee full read/write support or compatibility with every drive. IEEE-488 drive behavior and timing remain under development; use the appropriate interface and drive ROMs.

### Printers

- Commodore MPS-803 dot-matrix printer implementation
- IEC printer devices 4 and 5
- Character ROM, printhead, printing modes and virtual paper diagnostics
- Received-byte buffer inspection and IEC receiver diagnostics
- PNG and PDF virtual paper export implementations

### Tape and program images

- Tape: `.TAP`, `.T64`, `.DMP`
- Programs: `.PRG`, `.P00`
- Cassette play, stop, rewind and eject controls
- Program loading independently or while retaining an attached cartridge

### Control-port peripherals

- Digital joysticks and SDL3 gamepads
- Keyboard-configurable joystick mappings
- Analog paddles
- Commodore 1351 mouse
- Light pen on Control Port 1, including absolute host input, VIC-II latching, subcycle sampling, scheduled trigger latency and ML Monitor diagnostics

### User port and serial communications

- User-port device and signal-line emulation
- RS-232 adapter and serial device implementation
- TCP serial endpoint and virtual modem implementation
- Monitor-based loopback tests covering byte transfers, parity, serial formats, RTS/CTS flow control and error handling

### Memory, storage and sound expansion

- Commodore 1700 (128 KB), 1764 (256 KB) and 1750 (512 KB) REU models
- Custom REU configurations of 1, 2, 4, 8 and 16 MB
- IDE64 storage-image support
- IEEE-488 interface cartridge
- Multi-SID sound expansion with independent chip configuration

Peripheral implementations are at varying stages of validation; their presence does not imply complete hardware or software compatibility.

## Integrated ML Monitor and debugger

The built-in machine-language monitor is a central part of the project. It provides direct access to emulated hardware and supports software debugging, timing investigations, compatibility testing and emulator development.

| Area | Capabilities |
| --- | --- |
| CPU | Registers, execution state, micro-operations, stack and bus arbitration |
| Memory | Inspection, editing, disassembly, assembly and PLA decoding |
| Execution | Breakpoints, read/write watchpoints, stepping, step-over, tracing and asynchronous break notifications |
| VIC-II | Hardware state, raster timing and light-pen diagnostics |
| SID | Chip enumeration, installation/removal, configuration, register inspection and audio diagnostics |
| CIA | Registers, timers, ports, TOD, interrupts and serial state |
| Cartridges | Mapping and bank inspection |
| Peripheral buses | IEEE-488 bus signals, parallel data, devices and pending transitions |
| Printer | Status, ROM, printhead, IEC state, virtual paper and received data |
| User port | Device state, signal lines, RS-232 diagnostics and loopback self-tests |
| Performance | Runtime statistics, reset controls and component-level profiling |

Example commands:

```text
help
d $C000 20
bp $E000
watch $D020
cpu regs
cpu busarb
vic all
cia 1 all
cia 2 timers
sid
sid audio
ieee488bus status
printer list
printer paper
userport rs232
userport rs232 test
cart info
pla
perf
g
```

Press **F12** to toggle the monitor. Use `help` for the current command syntax and available subcommands; interfaces continue to evolve during alpha development.

## Performance instrumentation

Recent development introduces a dedicated runtime statistics and sampled profiling subsystem to make performance problems observable rather than relying solely on perceived speed or frame rate.

Instrumentation includes:

- Active emulation time, completed frames and executed cycles
- Audio samples generated and consumed, buffer occupancy and underruns
- Audio buffer time and estimated timing deficit or surplus
- Sampled component-level emulation performance profiling
- Detailed profiling of VIC-II begin-cycle work
- ML Monitor access to performance statistics and reset controls

This supports comparing different workloads, identifying expensive code paths, and diagnosing audio starvation. Profiling is a development tool, not a claim of benchmark superiority or guaranteed real-time performance on every host.

## User interface

The graphical interface is built using SDL3, SDL3 Renderer, Dear ImGui docking and SDL3 gamepad APIs. It provides:

- Cartridge, disk, tape and program loading
- Drive model/device selection, cartridge controls, IDE64 storage and REU configuration
- PAL/NTSC selection and multi-SID management (model, base address, enablement, volume, mute, panning, installation/removal)
- Control-port device configuration, including joystick/gamepad assignment and light-pen attachment
- Save/load states, warm/cold resets and pause/resume
- Integrated ML Monitor access
- Graphical first-run ROM setup and integrated firmware management
- CB64 branding across the main emulator, ROM wizard and monitor windows

## Current development focus

| Workstream | Focus |
| --- | --- |
| Performance | Profile hot paths and reduce overhead while preserving timing behavior |
| VIC-II | Cycle and pixel accuracy, badlines, sprite fetch/display timing and raster edge cases |
| CPU and bus | Arbitration, open-bus behavior and interrupt-edge timing |
| SID | Multi-SID validation, audio timing, analog behavior and waveform/envelope accuracy |
| CIA and peripherals | Timing edge cases, light-pen behavior, IEC and disk-drive compatibility |
| Media | Cartridge mapper coverage, fastloaders and timing-sensitive software |
| Reliability | Save-state compatibility, configuration persistence and regression testing |
| Tooling | ML Monitor diagnostics, profiling, UI usability and build documentation |
| Distribution | Clean-machine testing, installer upgrade validation, automated GitHub Actions builds and release publishing |

These are ongoing development priorities, not promised release dates or guarantees of complete implementation.

## Building from source

CB64 supports both Code::Blocks and CMake build systems. Both build systems compile the same emulator source code.

### Requirements

- C++23-compatible compiler
- CMake 3.25 or newer (for CMake builds)
- Ninja (for CMake builds)
- SDL3
- SDL3_net
- Boost.Program_options (configuration file parsing)
- Dear ImGui docking branch with SDL3 and SDLRenderer3 backends

Third-party license texts are available in the [`licenses/`](licenses/) directory.

### Current development environment

| Component | Version |
| --- | --- |
| Compiler | MinGW-w64 GCC 14.2.0 |
| Architecture | Windows x86_64 |
| C++ standard | C++23 |
| CMake | 3.31.5 |
| Ninja | 1.12.1 |
| SDL3 | 3.4.8 |
| SDL3_net | Locally compiled SDK |
| Boost | 1.88 |
| Dear ImGui | Docking branch |
| IDE | Code::Blocks |

Other compatible versions may work but have not been fully validated.

### Building with CMake (Windows)

CMake provides an alternative to Code::Blocks and establishes the foundation for automated builds and cross-platform development.

Ensure that CMake, Ninja, g++, and windres are available through your system PATH.

#### Default SDK locations

| Dependency | Default location |
| --- | --- |
| SDL3 | `C:/SDK/SDL3-3.4.8/x86_64-w64-mingw32` |
| SDL3_net | `C:/SDK/SDL3_net-source` |
| Boost | `C:/SDK/boost` |

These locations can be overridden using the CMake cache variables `SDL3_ROOT`, `SDL3_NET_ROOT`, and `BOOST_SDK_ROOT`.

#### Release build

```powershell
cmake --preset windows-release
cmake --build --preset windows-release --parallel 4
```

The Release executable is generated at:

`build/windows-release/bin/Commodore.exe`

#### Debug build

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --parallel 4
```

The Debug executable is generated at:

`build/windows-debug/bin/Commodore.exe`

Debug builds include debugging symbols, additional compiler warnings, and a console window for diagnostic output.

#### Automatic runtime deployment

CMake automatically deploys the required runtime files alongside the executable:

- SDL3.dll
- SDL3_net.dll
- libgcc_s_seh-1.dll
- libstdc++-6.dll
- libwinpthread-1.dll
- Default commodore.cfg

Dear ImGui is compiled directly from the source files included in the repository.

Windows application resources, including the custom CB64 icon and executable version metadata, are also compiled automatically.

#### Custom SDK locations

SDK locations can be overridden during configuration:

```powershell
cmake --preset windows-release `
    -DSDL3_ROOT="C:/SDK/SDL3" `
    -DSDL3_NET_ROOT="C:/SDK/SDL3_net" `
    -DBOOST_SDK_ROOT="C:/SDK/boost"
```

Adjust these paths to match your installed SDKs. The SDKs must contain compatible headers, libraries, and runtime DLLs.

### Building with Code::Blocks (Windows)

Code::Blocks remains a supported development environment.

1. Install the required SDL3, SDL3_net, and Boost development libraries.
2. Configure compiler include directories and library search paths.
3. Include the Dear ImGui source files and matching SDL3 backends.
4. Link SDL3, SDL3_net, and Boost.Program_options.
5. Configure the compiler to use GNU C++23.
6. Build using the Debug or Release configuration.
7. Ensure the required runtime DLLs and default configuration file are available alongside the executable.

CMake and Ninja are not required when building with Code::Blocks.

### Windows distribution packaging

PowerShell scripts are provided for generating standalone Windows distribution packages.

#### Package a CMake build

```powershell
.\scripts\package-windows.ps1 -BuildSystem CMake
```

#### Package a Code::Blocks build

```powershell
.\scripts\package-windows.ps1 -BuildSystem CodeBlocks
```

#### Generate a portable ZIP

```powershell
.\scripts\package-windows.ps1 -BuildSystem CMake -Portable -Zip
```

#### Generate the Windows installer

After generating the standard distribution package, run:

```powershell
.\scripts\build-installer.ps1
```

Inno Setup is required to generate the Windows installer.

Distribution packages are generated in the `dist/` directory.

Package filenames are automatically derived from the centralized version information in `include/Version.h`.

Existing distribution packages are protected against accidental overwriting.

Proprietary Commodore firmware is not included in distribution packages.

### Linux and macOS

CB64 uses portable libraries and includes CMake build infrastructure to support future cross-platform development.

Linux and macOS build configurations, platform-specific dependencies, runtime behavior, and distribution packages remain under development.

Windows x64 is currently the documented build and distribution platform.

## Running

Launch the emulator, select PAL or NTSC mode, and attach the desired cartridge, disk, tape or program image through the menu bar. Configure the relevant drives and input devices, and use the ML Monitor when inspecting execution. Use legally obtained ROM and media images where required.

### Global shortcuts

| Shortcut | Action |
| --- | --- |
| F12 | Toggle ML Monitor |
| Ctrl+Space | Pause/resume |
| Ctrl+W | Warm reset |
| Ctrl+Shift+R | Cold reset |
| Alt+P | Cassette play |
| Alt+S | Cassette stop |
| Alt+R | Cassette rewind |
| Alt+E | Cassette eject |

## Configuration and application data

CB64 is launched directly through its executable or Windows shortcuts. Media loading and emulator controls are accessed through the graphical interface. Legacy command-line options are no longer supported; ML Monitor commands remain available within the application.

| Data | Installed Windows location | Portable location (relative to executable) |
| --- | --- | --- |
| Main configuration | `%APPDATA%/Commodore/commodore.cfg` | `commodore.cfg` |
| SID configuration | `%APPDATA%/Commodore/sid.cfg` | `sid.cfg` |
| ImGui layout | `%APPDATA%/Commodore/imgui.ini` | `imgui.ini` |
| Managed firmware | `%LOCALAPPDATA%/Commodore/roms/` | `data/roms/` |
| Application state directory | `%LOCALAPPDATA%/Commodore/state/` | `state/` |
| Application log | `%LOCALAPPDATA%/Commodore/logs/commodore.log` | `state/logs/commodore.log` |

Portable mode is enabled by the presence of `portable.flag` alongside `Commodore.exe`. Standard installations keep user data separate from installed application files. The installer is designed to preserve existing configuration and firmware during upgrades and uninstallation, and blocks installation over a portable directory. Back up personal media, firmware, settings and saved states before upgrading; compatibility between alpha versions is not guaranteed.

## Project status and compatibility

This is an actively developed alpha emulator, not a fully validated Commodore 64 implementation. Implemented features can still contain timing or compatibility defects. Areas requiring further testing include cycle-exact VIC-II behavior, pixel-level edge cases, SID analog filters, CIA timing, IEC and drive timing, uncommon cartridge hardware, save-state compatibility across versions, copy protection and timing-sensitive demos.

## Feedback, testing and community

Feedback from Commodore enthusiasts, emulator developers and software authors is welcome. Useful areas for community involvement include reproducing compatibility problems, hardware behavior research, comparing results with real machines, reporting monitor diagnostics, and testing games, demos and utilities.

When [reporting an issue](https://github.com/cbroschard/Commodore-64-Emulator/issues), include:

- Emulator version or commit, host OS and build configuration
- Software title, media format and steps to reproduce
- PAL/NTSC mode, cartridge configuration, drive model and device number
- SID and input-device configuration where relevant
- Expected versus actual behavior, monitor output, screenshots or performance/audio statistics where useful

## 💬 Community and Discussions

Community participation is welcome! Whether you are a Commodore enthusiast, emulator developer, hardware researcher, or retrocomputing hobbyist, there are many ways to help move this project forward.

Visit [GitHub Discussions](https://github.com/cbroschard/Commodore-64-Emulator/discussions) to:

- Discuss emulation accuracy and hardware behavior.
- Share software compatibility and testing results.
- Suggest new features and hardware peripherals.
- Discuss performance improvements and optimization opportunities.
- Share Commodore 64 hardware documentation and technical research.
- Ask questions about the emulator and its development.
- Discuss potential contributions.

For reproducible bugs and specific technical issues, please use [GitHub Issues](https://github.com/cbroschard/Commodore-64-Emulator/issues).

Community feedback, hardware research, and compatibility testing are valuable to the continued development of this emulator.

Contact the copyright holder before submitting or distributing code modifications outside the permissions of the license below.

## License

Copyright © 2025–2027 Christopher Broschard.  
All rights reserved.

This source code is provided for personal, educational, and non-commercial use only.

Redistribution, modification, or use of this code, in whole or in part, for any other purpose is prohibited without the prior written consent of the copyright holder.

This project is an independent, unofficial Commodore 64 emulator. It is not affiliated with, endorsed by, or sponsored by Commodore or its affiliated companies. All third-party trademarks belong to their respective owners.

Third-party dependencies are licensed separately:

- Boost.Program_options — Boost Software License 1.0
- SDL3 — zlib License
- SDL3_net — zlib License
- Dear ImGui docking branch — MIT License

See the `licenses/` directory for the complete third-party license texts.

## Acknowledgements

This project benefits from documentation, testing material and research produced by the Commodore community, including the Commodore 64 Programmer's Reference Guide, MOS Technology hardware documentation, VIC-II and SID research, VICE emulator behavior and documentation, C64-Wiki, Codebase64, Lemon64, and the broader Commodore preservation and reverse-engineering community.

Thanks also to the developers and contributors behind SDL3, SDL3_net, Boost.Program_options and Dear ImGui.
