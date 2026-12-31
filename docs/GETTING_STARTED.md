\# CB64 — Getting Started



CB64 is an independent Commodore 64 emulator developed by Christopher Broschard. It provides Commodore 64 hardware emulation, an integrated machine-language monitor, peripheral support and a graphical user interface.



\## System Requirements



\- Windows 10 or Windows 11 (64-bit)

\- Compatible graphics hardware

\- Keyboard and mouse

\- Legally obtained Commodore 64 ROM files

\- Optional gamepad or joystick



No separate installation of SDL, Boost, MinGW or Code::Blocks is required when using the Windows distribution.



\## Downloading CB64



Visit the official project release page:



https://github.com/cbroschard/Commodore-64-Emulator/releases



Select one of the available Windows distributions:



\- \*\*Windows Setup:\*\* Recommended for most users.

\- \*\*Portable ZIP:\*\* Recommended for users who prefer a self-contained installation.



\## Windows Installation



1\. Download the Windows Setup executable.

2\. Run the installer.

3\. Select your installation directory.

4\. Optionally create a desktop shortcut.

5\. Complete the installation.

6\. Launch the emulator from the Start menu or desktop shortcut.



Administrator privileges are required to install the application, but are not normally required to run it.



\## Portable Installation



1\. Download the portable ZIP archive.

2\. Extract all files into a writable directory.

3\. Ensure that `portable.flag` is present.

4\. Launch `Commodore.exe`.



Portable mode stores configurations, ROMs and application data within the extracted directory.



Do not run the emulator directly from inside the ZIP archive.



\## First-Time ROM Setup



CB64 does not distribute proprietary Commodore firmware.



When required ROM files are missing, the graphical ROM setup wizard will automatically appear.



The following system ROMs are required:



| ROM | Required Size |

|---|---:|

| BASIC | 8 KB |

| KERNAL | 8 KB |

| Character Generator | 4 KB |



You may select each ROM individually or scan a directory containing your legally obtained firmware files.



The wizard also supports installation of optional firmware for supported disk drives and printers.



Once the required system ROMs have been installed, select \*\*Launch Emulator\*\*.



The setup wizard will not normally appear again unless required ROM files are missing or invalid.



\## Loading Software



CB64 supports several Commodore media formats, including disk images, cartridge images, tape images and program files.



Use the emulator's graphical interface to select the appropriate media type and attach or load your software.



Compatibility varies depending on the software and emulated hardware.



\## Machine-Language Monitor



Press \*\*F12\*\* to toggle the integrated machine-language monitor.



The monitor provides access to CPU registers, memory, disassembly, breakpoints, hardware diagnostics and performance statistics.



Enter `help` in the monitor to view available commands.



\## Configuration and User Data



For a standard Windows installation, configuration files are stored in:



`%APPDATA%\\Commodore`



User firmware, application logs and state directories are stored in:



`%LOCALAPPDATA%\\Commodore`



Portable installations store their configuration and user data within the portable application directory.



\## Updating CB64



For standard installations, download and run the installer for the newer version.



The installer is designed to preserve existing user configurations, ROM files and saved states.



For portable installations, back up your existing configuration, data and state directories before updating.



Save-state compatibility between development versions is not guaranteed.



\## Uninstalling CB64



Open Windows Settings, select Installed Apps, locate Commodore 64 Emulator and select Uninstall.



The uninstaller is designed to remove application files and shortcuts while preserving user configurations, ROM files and saved states.



Portable installations can be removed by deleting their extracted directory. Back up any ROMs, saved states, disk images and personal configuration files before doing so.



\## Troubleshooting



\### The ROM setup wizard appears



Required system firmware is missing or could not be validated. Follow the wizard instructions to install the appropriate ROM files.



\### The emulator does not start



Ensure that all packaged DLL files are present alongside the executable. If using the portable version, extract the complete ZIP archive.



\### Windows displays a security warning



Development builds may not be digitally signed. Only obtain releases from the official project repository and verify their integrity before running them.



\### Reporting a Problem



Report issues at:



https://github.com/cbroschard/Commodore-64-Emulator/issues



Include the emulator version, operating system, steps to reproduce the problem and relevant log information.



\## Development Status



CB64 is currently under active alpha development. Some hardware features, software compatibility and timing behavior remain under development.



\## Trademark Disclaimer



CB64 is an independent, unofficial Commodore 64 emulator. It is not affiliated with, endorsed by, or sponsored by Commodore or its affiliated companies.



All third-party trademarks belong to their respective owners.



Refer to the project's existing license and third-party license documentation for applicable usage and redistribution terms.

