// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef EMULATORUI_H
#define EMULATORUI_H

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "UI/HelpCenter.h"
#include "Drive/IDriveIndicatorView.h"
#include "imgui/imgui.h"
#include "imgui/misc/cpp/imgui_stdlib.h"
#include "Common/MediaError.h"
#include "Printer/PrinterOutput.h"
#include "Common/REUModel.h"
#include "Common/ROMManager.h"
#include "UiCommand.h"
#include "Version.h"

class EmulatorUI
{
    public:
        EmulatorUI();
        virtual ~EmulatorUI();

        void draw(SDL_Renderer* renderer);

        // Computer pulls and clears commands each frame
        std::vector<UiCommand> consumeCommands();

        inline void enqueueCommand(UiCommand::Type type) { push(type); }

        // Handle Drive Status if attached
        enum class DriveLightColor
        {
            Green,
            Red,
            Yellow,
            Amber
        };

        struct DriveLightView
        {
            std::string name;
            bool on = false;
            DriveLightColor color = DriveLightColor::Green;
        };

        struct DriveMechanismView
        {
            uint32_t mechanismId = 0;

            // Media
            bool diskInserted = false;
            std::string imagePath;

            // Motor / activity
            bool motorOn = false;

            // Head position
            int track = -1;
            int sector = -1;
        };

        struct DriveStatusView
        {
            int deviceNum = 8;
            bool present = false;
            bool diskInserted = false;

            std::vector<DriveMechanismView> mechanisms;

            std::string modelName;
            std::string imagePath;

            UiCommand::DriveType driveType = UiCommand::DriveType::None;

            std::vector<DriveLightView> lights;

            bool hasTrackSector = false;
            int track = -1;
            int sector = -1;
        };

        // Handle cartridges that have physical switches and buttons
        struct CartSwitchView
        {
            std::string name;
            std::vector<std::string> positions;
            uint32_t currentPos = 0;
        };

        struct CartButtonView
        {
            uint32_t index = 0;
            std::string name;
            bool enabled = true;
        };

        struct IDE64DeviceView
        {
            uint32_t index = 0;
            std::string name;
            bool present = false;
            bool readOnly = false;
            bool dirty = false;
            uint32_t sectors = 0;
        };

        struct T64EntryView
        {
            size_t index = 0;
            std::string filename;
            uint16_t startAddress = 0;
            uint16_t endAddress = 0;
        };

        // Printer status
        struct PrinterStatusView
        {
            bool attached = false;
            bool online = false;
            bool romLoaded = false;

            int deviceNum = 4;

            std::string modelName;

            std::size_t bytesReceived = 0;

            // Immutable virtual paper snapshot
            std::shared_ptr<const std::vector<PrinterOutput::Page>> pages;
        };

        struct SIDConfigView
        {
            uint8_t id = 0;
            uint16_t baseAddress = 0xD400;
            bool sid8580 = false;
            bool enabled = true;
            uint8_t volume = 100;
            int8_t panning = 0;
            bool muted = false;
        };

        struct CPURegisterView
        {
            bool available = false;

            uint8_t a = 0;
            uint8_t x = 0;
            uint8_t y = 0;
            uint8_t sp = 0;
            uint8_t sr = 0;

            uint16_t pc = 0;

            uint32_t totalCycles = 0;

            bool instructionBoundary = false;
        };

        struct SIDRegisterView
        {
            uint8_t id = 0;
            uint16_t baseAddress = 0xD400;

            bool sid8580 = false;
            bool enabled = false;
            bool muted = false;

            uint8_t volume = 100;
            int8_t panning = 0;

            std::array<uint8_t, 0x20> registers{};
        };

        struct VICRegisterView
        {
            bool available = false;

            // Raw hardware registers
            std::array<uint8_t, 0x40> registers{};

            // Raster timing
            uint16_t rasterLine = 0;
            uint8_t rasterCycle = 0;
            uint16_t rasterCompare = 0;
            bool badLine = false;

            // Display configuration
            bool displayEnabled = false;
            bool bitmapMode = false;
            bool multicolorMode = false;
            bool extendedColorMode = false;

            uint8_t xScroll = 0;
            uint8_t yScroll = 0;

            // Memory configuration
            uint16_t vicBank = 0;
            uint16_t screenAddress = 0;
            uint16_t characterAddress = 0;
            uint16_t bitmapAddress = 0;

            // Colors
            uint8_t borderColor = 0;
            uint8_t backgroundColor = 0;

            // Interrupts
            uint8_t irqStatus = 0;
            uint8_t irqMask = 0;
            bool irqAsserted = false;

            // Bus arbitration
            bool ba = true;
            bool aec = true;
        };

        struct CIARegisterView
        {
            bool available = false;

            uint8_t id = 0;
            uint16_t baseAddress = 0;

            std::array<uint8_t, 0x10> registers{};

            // Timer reload values
            uint16_t timerALatch = 0;
            uint16_t timerBLatch = 0;

            // Interrupt state
            uint8_t irqMask = 0;
            uint8_t irqStatus = 0;
            bool irqAsserted = false;

            // Time-of-day clock
            std::array<uint8_t, 4> todClock{};
            std::array<uint8_t, 4> todAlarm{};

            bool todStopped = false;
            bool todLatched = false;
            bool todAlarmSetMode = false;

            // Serial interface
            bool cntLevel = false;
            bool spLevel = false;

            uint8_t shiftRegister = 0;
            uint8_t shiftCount = 0;
        };

        struct REURegisterView
        {
            bool available = false;
            bool enabled = false;

            REUModel model = REUModel::None;
            uint32_t ramSize = 0;

            std::array<uint8_t, 0x0B> registers{};

            // Live registers
            uint16_t c64Address = 0;
            uint32_t reuAddress = 0;
            uint16_t transferLength = 0;
            uint32_t transferLengthBytes = 0;

            // Shadow registers
            uint16_t shadowC64Address = 0;
            uint32_t shadowREUAddress = 0;
            uint16_t shadowTransferLength = 0;

            // DMA state
            bool dmaInProgress = false;
            bool dmaRequested = false;
            bool ownsDMABus = false;

            uint8_t dmaPhase = 0;
            uint8_t transferType = 0;
            uint32_t remaining = 0;

            bool verifyFailed = false;
            bool endOfBlock = false;
        };

        struct PLARegisterView
        {
            bool available = false;

            // CPU port registers
            bool cpuPortAvailable = false;

            uint8_t cpuDDR = 0;
            uint8_t cpuPort = 0;
            uint8_t effectivePort = 0;

            // PLA configuration
            uint8_t memoryControl = 0;
            uint8_t modeIndex = 0;

            bool loram = false;
            bool hiram = false;
            bool charen = false;

            // Cartridge signals
            bool game = true;
            bool exrom = true;

            bool cartridgeAttached = false;
            bool gameKillerOverride = false;

            // CPU memory mapping
            std::array<const char*, 16> banks{};
        };

        struct DisassemblyLineView
        {
            uint16_t address = 0;
            uint8_t opcode = 0;
            uint8_t length = 0;

            std::string text;

            bool currentInstruction = false;
        };

        struct DisassemblyView
        {
            bool available = false;

            uint16_t currentPC = 0;

            std::vector<DisassemblyLineView> lines;
        };

        struct DebuggerViewState
        {
            CPURegisterView cpu;
            VICRegisterView vic;

            std::vector<SIDRegisterView> sids;

            CIARegisterView cia1;
            CIARegisterView cia2;

            REURegisterView reu;
            PLARegisterView pla;

            DisassemblyView disassembly;
        };

        struct MediaViewState
        {
            bool diskAttached                   = false;       std::string diskPath;
            bool cartAttached                   = false;       std::string cartPath;
            bool cartSupportsPRGLoading         = false;
            bool tapeAttached                   = false;       std::string tapePath;
            bool prgAttached                    = false;       std::string prgPath;

            // IEEE-488 cartridge / peripheral availability
            bool ieee488MapperActive            = false;

            bool reuEnabled                     = false;       uint32_t reuSizeKB = 0;

            bool virtualModemAttached           = false;
            bool virtualModemOnline             = false;

            uint32_t rs232Baud                  = 300;

            bool swiftLinkEnabled               = false;
            uint16_t swiftLinkBaseAddress       = 0xDE00;

            bool turbo232VirtualModemAttached   = false;
            bool turbo232VirtualModemOnline     = false;

            bool turbo232Enabled                = false;
            uint16_t turbo232BaseAddress        = 0xDE00;

            bool swiftLinkVirtualModemAttached  = false;
            bool swiftLinkVirtualModemOnline    = false;

            bool joy1Attached                   = false;
            bool joy2Attached                   = false;

            bool lightPenAttached               = false;

            std::string pad1Name                = "None";
            std::string pad2Name                = "None";

            bool paddles1Attached               = false;
            bool paddles2Attached               = false;

            // Commodore 1351 mouse state
            bool mouse1Attached                 = false;
            bool mouse2Attached                 = false;

            int activeMousePort                 = 0;
            float mouseSensitivity              = 1.0f;

            bool paused                         = false;
            bool pal                            = true;

            bool t64Attached                    = false;
            size_t selectedT64Entry             = 0;
            uint64_t tapePosition               = 0;
            uint64_t tapeTotalCycles            = 0;

            bool tapePlaying                    = false;
            bool tapeMotorOn                    = false;

            std::vector<T64EntryView> t64Entries;

            std::vector<DriveStatusView> drives;

            PrinterStatusView printer;

            std::vector<CartSwitchView> cartSwitches;
            std::vector<CartButtonView> cartButtons;

            std::vector<SIDConfigView> sidConfigs;

            bool ide64Available                 = false;
            std::vector<IDE64DeviceView> ide64Devices;

            // Debugger state
            DebuggerViewState debugger;
        };

        void setMediaViewState(const MediaViewState& s);

        inline bool isFileDialogOpen() const { return fileDlg.open; }

        // Error helpers
        void showMediaLoadError(const MediaError& error);

        void releasePrinterPreviewTexture();

        void setLogDirectory(const std::filesystem::path& path);
        void setROMDirectory(const std::filesystem::path& path);
        void setROMPath(ROMType type, const std::string& path);
        void openROMManager();

    private:
        bool fileDialogOpen_;
        std::string pendingPath_;
        UiCommand::Type pendingType_;

        uint32_t pendingIDE64DeviceIndex_;
        bool pendingIDE64ReadOnly_;
        uint32_t pendingIDE64Sectors_;

        int pendingDevice_;
        UiCommand::DriveType pendingDriveType_;
        uint32_t pendingMechanism_;

        bool joy1Attached;
        bool joy2Attached;
        std::string pad1Name;
        std::string pad2Name;

        bool paddles1Attached;
        bool paddles2Attached;

        HelpCenter helpCenter;
        bool keyboardShortcutsOpen;

        // Media error dialog queue
        std::deque<MediaError> mediaErrorQueue_;
        MediaError mediaError;
        bool mediaErrorActive_;

        struct FileDialog
        {
            enum class Mode
            {
                OpenExisting,
                SaveAs,
                SelectDirectory
            };

            bool open = false;
            bool allowOverwrite = false;
            Mode mode = Mode::OpenExisting;

            std::string title;
            std::filesystem::path currentDir;
            std::vector<std::string> allowedExtensions;

            std::string selectedEntry;
            std::string fileName;
            std::string error;
        };
        FileDialog fileDlg;

        std::vector<UiCommand> out_;
        mutable std::mutex outMutex_;

        MediaViewState view_;
        mutable std::mutex viewMutex_;

        // Printer preview
        bool printerPreviewOpen;
        std::size_t printerPreviewPage;
        float printerPreviewZoom;
        SDL_Texture* printerPreviewTexture;
        int printerTextureWidth;
        int printerTextureHeight;

        // Track the page currently uploaded to the texture.
        std::size_t printerTexturePage;

        std::shared_ptr<const std::vector<PrinterOutput::Page>> printerTextureSnapshot;

        std::filesystem::path logDirectory_;

        // ROM Manager
        bool romManagerOpen_ = false;
        bool romStatusDirty_ = true;
        ROMType pendingROMType_ = ROMType::BASIC;
        bool pendingROMReplace_ = false;
        ROMType pendingROMRemoval_ = ROMType::BASIC;
        bool romRemovalRequested_ = false;

        std::map<ROMType, bool> removableROMs_;

        std::filesystem::path romDirectory_;

        std::map<ROMType, std::string> romPaths_;
        std::map<ROMType, std::string> availableROMPaths_;
        std::map<ROMType, std::string> romChecksums_;

        bool romBulkImportRequested_ = false;

        std::vector<ROMCandidate> romBulkCandidates_;

        void startROMDirectoryDialog();

        void prepareROMBulkImport(const std::filesystem::path& directory);

        void drawROMBulkImportConfirmation();

        void drawROMManager();
        void refreshROMStatus();
        void drawROMRemovalConfirmation();
        void pushRemoveROM(ROMType type);
        void startROMFileDialog(ROMType type, bool replaceExisting = false);

        void openLogDirectory();

        // Printer paper controls
        bool printerFollowCurrentPage;

        std::size_t pendingPrinterPageIndex_;

        // Paper deletion confirmation
        enum class PrinterClearAction
        {
            None,
            CurrentPage,
            AllPages
        };

        PrinterClearAction printerClearAction = PrinterClearAction::None;

        // New SID configuration
        uint16_t newSIDAddress_;
        int newSIDModel_;

        // ML Monitor
        bool showDebugger_;

        void installMenu(const MediaViewState& v);
        void startFileDialog(const char* title, std::initializer_list<const char*> exts, UiCommand::Type type);
        void startSaveFileDialog(const char* title, std::initializer_list<const char*> exts, UiCommand::Type type, bool allowOverwrite = false);
        void startDiskFileDialog(int deviceNum, UiCommand::DriveType driveType, uint32_t mechanism = 0);
        void startCreateBlankDiskDialog(int deviceNum, UiCommand::DriveType driveType);
        void drawFileDialog();

        void drawKeyboardShortcutsTable();

        void startIDE64LoadImageDialog(uint32_t deviceIndex, bool readOnly);
        void startIDE64CreateImageDialog(uint32_t deviceIndex);
        void drawIDE64Menu(const MediaViewState& v);

        bool driveHasDisk(const MediaViewState& v, int dev);
        void drawDriveDiskMenu(const MediaViewState& v, int dev);
        void pushEjectDisk(int deviceNum, uint32_t mechanism = 0);
        UiCommand::DriveType getDriveTypeForDev(const MediaViewState& v, int dev) const;

        void push(UiCommand::Type t, std::string path = {}, int deviceNum = 8, UiCommand::DriveType driveType = UiCommand::DriveType::D1541);

        void pushSetCartSwitch(uint32_t switchIndex, uint32_t switchPos);
        void pushCartButton(uint32_t buttonIndex);

        void pushLoadIDE64Image(uint32_t deviceIndex, const std::string path, bool readOnly);
        void pushCreateIDE64Image(uint32_t deviceIndex, const std::string path, uint32_t sectors);
        void pushSaveIDE64Image(uint32_t deviceIndex);
        void pushEjectIDE64Image(uint32_t deviceIndex);

        void pushSelectT64Entry(size_t index);

        void pushSetRS232Baud(uint32_t baud);

        void pushSetREU(REUModel model);

        // Mouse commands
        void pushSetActiveMousePort(int port);
        void pushSetMouseSensitivity(float sensitivity);

        bool isAllowedByExtension(const std::filesystem::path& path) const;
        void emitChosenPath(const std::filesystem::path& path);

        void drawDriveStatus(const MediaViewState& v);
        void drawDriveLights(const DriveStatusView& drive);

        void drawMouseMenu(const MediaViewState& v);

        // Printer menu
        void drawPrinterMenu(const MediaViewState& v);

        // Printer commands
        void pushSetPrinterOnline(bool online);

        // Printer preview methods
        void drawPrinterPreview(const MediaViewState& v, SDL_Renderer* renderer);
        bool updatePrinterPreviewTexture(SDL_Renderer* renderer, const PrinterStatusView& printer);

        void drawPrinterPaperControls();
        void drawPrinterExportControls();

        ImU32 toImGuiColor(DriveLightColor color, bool on);
        EmulatorUI::DriveLightColor toUiColor(IDriveIndicatorView::DriveIndicatorColor c);

        // Error Helpers
        const char* mediaTypeName(MediaType type);
        const char* mediaOperationName(MediaOperation operation);

        // Graphical Debugger
        void drawDebugger(const MediaViewState& v);
        void drawCPURegisters(const MediaViewState& v);
        void drawDisassembly(const MediaViewState& v);
        void drawHardwareRegisters(const MediaViewState& v);

        // VIC-II inspector tabs
        void drawVICOverview(const MediaViewState& v);
        void drawVICRegisters(const MediaViewState& v);
        void drawVICRawRegisters(const MediaViewState& v);
        void drawVICSprites(const MediaViewState& v);
        void drawC64Color(uint8_t color);

        // SID inspector tabs
        void drawSIDRegisters(const MediaViewState& v);
        void drawSIDOverview(const SIDRegisterView& sid);
        void drawSIDVoices(const SIDRegisterView& sid);
        void drawSIDFilter(const SIDRegisterView& sid);
        void drawSIDRawRegisters(const SIDRegisterView& sid);

        // Shared CIA inspector
        void drawCIARegisters(const CIARegisterView& cia);
        void drawCIAOverview(const CIARegisterView& cia);
        void drawCIATimers(const CIARegisterView& cia);
        void drawCIATOD(const CIARegisterView& cia);
        void drawCIARawRegisters(const CIARegisterView& cia);
        void drawCIA1Registers(const MediaViewState& v);
        void drawCIA2Registers(const MediaViewState& v);

        // REU inspector tabs
        void drawREURegisters(const MediaViewState& v);
        void drawREUOverview(const REURegisterView& reu);
        void drawREUDMA(const REURegisterView& reu);
        void drawREURawRegisters(const REURegisterView& reu);

        // PLA inspector tabs
        void drawPLARegisters(const MediaViewState& v);
        void drawPLAOverview(const PLARegisterView& pla);
        void drawPLAMemoryMap(const PLARegisterView& pla);
};

#endif // EMULATORUI_H
