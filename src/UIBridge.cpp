// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <exception>
#include <SDL3/SDL.h>
#include "Cartridge.h"
#include "Cartridge/CartridgeMapper.h"
#include "Cartridge/IHasButton.h"
#include "Cartridge/IHasIDE64Storage.h"
#include "Cartridge/IHasSwitch.h"
#include "Input/InputManager.h"
#include "Common/MediaError.h"
#include "MediaManager.h"
#include "Common/ROMManager.h"
#include "UIBridge.h"

UIBridge::UIBridge(EmulatorUI& ui,
                   ExpansionManager& expansionManager,
                   MediaManager* media,
                   InputManager* input,
                   std::atomic<bool>& uiPaused,
                   std::atomic<bool>& running,
                   UIBridge::StateFn saveState,
                   UIBridge::StateFn loadState,
                   UIBridge::ResetFn warmReset,
                   UIBridge::ResetFn coldReset,
                   UIBridge::StringFn setVideoMode,
                   UIBridge::VoidFn enterMonitor,
                   UIBridge::VoidFn stepInstruction,
                   UIBridge::BoolFn isPal,
                   UIBridge::BoolFn isMonitorOpen,
                   UIBridge::SIDConfigsFn getSIDConfigs,
                   UIBridge::SetSIDMutedFn setSIDMuted,
                   UIBridge::SetSIDVolumeFn setSIDVolume,
                   UIBridge::SetSIDPanningFn setSIDPanning,
                   UIBridge::SetSIDEnabledFn setSIDEnabled,
                   UIBridge::SetSIDModelFn setSIDChipModel,
                   UIBridge::SetSIDAddressFn setSIDAddress,
                   UIBridge::AddSIDFn addSID,
                   UIBridge::RemoveSIDFn removeSID,
                   UIBridge::DebuggerStateFn getDebuggerState)
    : ui_(ui),
      expansionManager_(expansionManager),
      media_(media),
      input_(input),
      uiPaused_(uiPaused),
      running_(running),
      saveState_(std::move(saveState)),
      loadState_(std::move(loadState)),
      warmReset_(std::move(warmReset)),
      coldReset_(std::move(coldReset)),
      setVideoMode_(std::move(setVideoMode)),
      enterMonitor_(std::move(enterMonitor)),
      stepInstruction_(std::move(stepInstruction)),
      isPal_(std::move(isPal)),
      getSIDConfigs_(std::move(getSIDConfigs)),
      setSIDMuted_(std::move(setSIDMuted)),
      setSIDVolume_(std::move(setSIDVolume)),
      setSIDPanning_(std::move(setSIDPanning)),
      setSIDEnabled_(std::move(setSIDEnabled)),
      setSIDChipModel_(std::move(setSIDChipModel)),
      setSIDAddress_(std::move(setSIDAddress)),
      addSID_(std::move(addSID)),
      removeSID_(std::move(removeSID)),
      getDebuggerState_(std::move(getDebuggerState)),
      manualPaused_(false),
      dialogPaused_(false),
      isMonitorOpen_(std::move(isMonitorOpen))
{

}

UIBridge::~UIBridge() = default;

void UIBridge::refreshPauseState()
{
    dialogPaused_ = ui_.isFileDialogOpen();
    const bool monitorOpen = isMonitorOpen_ ? isMonitorOpen_() : false;
    uiPaused_ = (manualPaused_ || dialogPaused_ || monitorOpen);
}

EmulatorUI::MediaViewState UIBridge::buildMediaViewState() const
{
    EmulatorUI::MediaViewState s;

    s.ieee488MapperActive = false;

    if (media_)
    {
        const auto& m               = media_->getState();
        s.diskAttached              = m.diskAttached;
        s.diskPath                  = m.diskPath;
        s.cartAttached              = m.cartAttached;
        s.cartPath                  = m.cartPath;
        s.cartSupportsPRGLoading    = media_->canLoadPRGWithCartridge();
        s.tapeAttached              = m.tapeAttached;
        s.tapePosition              = media_->getTapePosition();
        s.tapeTotalCycles           = media_->getTotalTapeCycles();
        s.tapePlaying               = media_->isTapePlaying();
        s.tapeMotorOn               = media_->isTapeMotorOn();
        s.tapePath                  = m.tapePath;
        s.t64Attached               = false;
        s.selectedT64Entry          = 0;

        s.t64Entries.clear();

        if (m.tapeAttached)
        {
            media_->fillT64EntryViews(s.t64Entries, s.selectedT64Entry);
            s.t64Attached   = !s.t64Entries.empty();
        }

        s.prgAttached               = m.prgAttached;
        s.prgPath                   = m.prgPath;

        s.reuEnabled                = m.reuEnabled;
        s.reuSizeKB                 = static_cast<uint32_t>(bytesForREUModel(m.reuModel) / 1024);

        media_->fillDriveStatusViews(s.drives);
        media_->fillPrinterStatusView(s.printer);
    }

    if (input_)
    {
        s.joy1Attached = input_->isJoy1Attached();
        s.joy2Attached = input_->isJoy2Attached();

        s.lightPenAttached = input_->isLightPenAttached();

        s.paddles1Attached = input_->isPaddles1Attached();
        s.paddles2Attached = input_->isPaddles2Attached();

        // Commodore 1351 mouse
        s.mouse1Attached = input_->isMouse1Attached();
        s.mouse2Attached = input_->isMouse2Attached();

        s.activeMousePort = input_->getActiveMousePort();
        s.mouseSensitivity = input_->getMouseSensitivity();

        auto* p1 = input_->getPad1();
        auto* p2 = input_->getPad2();

        const char* pad1Name = p1 ? SDL_GetGamepadName(p1) : nullptr;
        const char* pad2Name = p2 ? SDL_GetGamepadName(p2) : nullptr;

        s.pad1Name = pad1Name ? pad1Name : "None";
        s.pad2Name = pad2Name ? pad2Name : "None";
    }
    else
    {
        s.joy1Attached = false;
        s.joy2Attached = false;
        s.pad1Name = "None";
        s.pad2Name = "None";
    }

    s.paused = uiPaused_.load();
    s.pal    = isPal_ ? isPal_() : false;

    // Capture graphical debugger state.
    if (getDebuggerState_)
        s.debugger = getDebuggerState_();

    if (getSIDConfigs_)
        s.sidConfigs = getSIDConfigs_();

    s.virtualModemAttached = expansionManager_.isVirtualModemAttached();
    s.virtualModemOnline = expansionManager_.isVirtualModemOnline();
    s.rs232Baud = expansionManager_.getRS232Baud();

    s.swiftLinkEnabled = expansionManager_.isSwiftLinkEnabled();
    s.swiftLinkBaseAddress = expansionManager_.getSwiftLinkBaseAddress();
    s.swiftLinkVirtualModemAttached = expansionManager_.isSwiftLinkVirtualModemAttached();
    s.swiftLinkVirtualModemOnline = expansionManager_.isSwiftLinkVirtualModemOnline();

    s.turbo232Enabled = expansionManager_.isTurbo232Enabled();
    s.turbo232BaseAddress = expansionManager_.getTurbo232BaseAddress();
    s.turbo232VirtualModemAttached = expansionManager_.isTurbo232VirtualModemAttached();
    s.turbo232VirtualModemOnline = expansionManager_.isTurbo232VirtualModemOnline();

    s.cartSwitches.clear();
    s.cartButtons.clear();

    s.ide64Available = false;
    s.ide64Devices.clear();

    if (media_ && s.cartAttached)
    {
        if (auto* cart = media_->getCartridge())
        {
            const CartridgeMapper* mapper = cart->getMapper();

            // Detect the IEEE-488 cartridge using its actual cartridge type.
            s.ieee488MapperActive = mapper != nullptr && cart->getType() == Cartridge::CartridgeType::IEEE_488;

            // Switch capability
            if (auto* hs = dynamic_cast<const IHasSwitch*>(mapper))
            {
                const uint32_t sc = hs->getSwitchCount();
                s.cartSwitches.reserve(sc);

                for (uint32_t si = 0; si < sc; ++si)
                {
                    EmulatorUI::CartSwitchView sw{};
                    sw.name = hs->getSwitchName(si);

                    const uint32_t pc = hs->getSwitchPositionCount(si);
                    sw.positions.reserve(pc);

                    for (uint32_t p = 0; p < pc; ++p)
                        sw.positions.emplace_back(hs->getSwitchPositionLabel(si, p));

                    sw.currentPos = hs->getSwitchPosition(si);

                    s.cartSwitches.push_back(std::move(sw));
                }
            }
            if (auto* hb = dynamic_cast<const IHasButton*>(mapper))
            {
                const uint32_t bc = hb->getButtonCount();
                s.cartButtons.reserve(bc);

                for (uint32_t bi = 0; bi < bc; ++bi)
                {
                    EmulatorUI::CartButtonView bu{};
                    bu.index = bi;
                    bu.name = hb->getButtonName(bi);
                    bu.enabled = true;

                    s.cartButtons.push_back(std::move(bu));
                }
            }
            if (auto* ide64 = dynamic_cast<const IHasIDE64Storage*>(mapper))
            {
                s.ide64Available = true;

                const uint32_t count = ide64->getIDE64DeviceCount();
                s.ide64Devices.reserve(count);

                for (uint32_t index = 0; index < count; ++index)
                {
                    EmulatorUI::IDE64DeviceView dev{};

                    dev.index = index;
                    dev.name = ide64->getIDE64DeviceName(index);
                    dev.present = ide64->isIDE64DevicePresent(index);
                    dev.readOnly = ide64->isIDE64DeviceReadOnly(index);
                    dev.dirty = ide64->isIDE64DeviceDirty(index);
                    dev.sectors = ide64->getIDE64DeviceSectorCount(index);

                    s.ide64Devices.push_back(std::move(dev));
                }
            }
        }
    }

    return s;
}

void UIBridge::processCommands()
{
    refreshPauseState();

    for (const auto& cmd : ui_.consumeCommands())
    {
        switch (cmd.type)
        {
            case UiCommand::Type::RemoveROM:
            {
                try
                {
                    if (!media_)
                    {
                        ui_.showMediaLoadError({MediaType::System, "", "Media manager unavailable.", MediaOperation::Configure});
                        break;
                    }

                    std::string error;

                    if (!ROMManager::removeROM(cmd.romType, cmd.romDirectory, error))
                    {
                        ui_.showMediaLoadError({MediaType::System, "", error, MediaOperation::Configure});
                        break;
                    }

                    // Clear firmware paths for future attachments.
                    switch (cmd.romType)
                    {
                        case ROMType::D1541Lo:
                            media_->setD1541LoROM("");
                            break;

                        case ROMType::D1541Hi:
                            media_->setD1541HiROM("");
                            break;

                        case ROMType::D1571:
                            media_->setD1571ROM("");
                            break;

                        case ROMType::D1581:
                            media_->setD1581ROM("");
                            break;

                        case ROMType::D2031Lo:
                            media_->setD2031LoROM("");
                            break;

                        case ROMType::D2031Hi:
                            media_->setD2031HiROM("");
                            break;

                        case ROMType::D4040FDC:
                            media_->setD4040FDCROM("");
                            break;

                        case ROMType::D4040Lo:
                            media_->setD4040LoROM("");
                            break;

                        case ROMType::D4040Hi1:
                            media_->setD4040HiROM1("");
                            break;

                        case ROMType::D4040Hi2:
                            media_->setD4040HiROM2("");
                            break;

                        case ROMType::MPS803:
                            media_->setMPS803ROM("");
                            break;

                        default:
                            break;
                    }

                    // Refresh the ROM Manager status.
                    ui_.setROMPath(cmd.romType, "");
                }
                catch (const std::exception& e)
                {
                    ui_.showMediaLoadError({MediaType::System, "", e.what(), MediaOperation::Configure});
                }

                break;
            }

            case UiCommand::Type::ImportROM:
            {
                try
                {
                    if (!media_)
                    {
                        ui_.showMediaLoadError({MediaType::System, cmd.path, "Media manager unavailable.", MediaOperation::Configure});
                        break;
                    }

                    std::string installedPath;
                    std::string error;

                    if (!ROMManager::importROM(cmd.romType, cmd.path, cmd.romDirectory, installedPath, error, cmd.replaceROM))
                    {
                        ui_.showMediaLoadError({MediaType::System, cmd.path, error, MediaOperation::Configure});
                        break;
                    }

                    // Update firmware paths for future peripheral attachments.
                    switch (cmd.romType)
                    {
                        case ROMType::D1541Lo:
                            media_->setD1541LoROM(installedPath);
                            break;

                        case ROMType::D1541Hi:
                            media_->setD1541HiROM(installedPath);
                            break;

                        case ROMType::D1571:
                            media_->setD1571ROM(installedPath);
                            break;

                        case ROMType::D1581:
                            media_->setD1581ROM(installedPath);
                            break;

                        case ROMType::D2031Lo:
                            media_->setD2031LoROM(installedPath);
                            break;

                        case ROMType::D2031Hi:
                            media_->setD2031HiROM(installedPath);
                            break;

                        case ROMType::D4040FDC:
                            media_->setD4040FDCROM(installedPath);
                            break;

                        case ROMType::D4040Lo:
                            media_->setD4040LoROM(installedPath);
                            break;

                        case ROMType::D4040Hi1:
                            media_->setD4040HiROM1(installedPath);
                            break;

                        case ROMType::D4040Hi2:
                            media_->setD4040HiROM2(installedPath);
                            break;

                        case ROMType::MPS803:
                            media_->setMPS803ROM(installedPath);
                            break;

                        default:
                            break;
                    }

                    // Update the graphical ROM Manager.
                    ui_.setROMPath(cmd.romType, installedPath);
                }
                catch (const std::exception& e)
                {
                    ui_.showMediaLoadError({MediaType::System, cmd.path, e.what(), MediaOperation::Configure});
                }
                break;
            }

            case UiCommand::Type::AttachDisk:
            {
                if (!media_)
                    break;

                DriveModel model = DriveModel::None;

                switch (cmd.driveType)
                {
                    case UiCommand::DriveType::D1541:
                        model = DriveModel::D1541;
                        break;

                    case UiCommand::DriveType::D1571:
                        model = DriveModel::D1571;
                        break;

                    case UiCommand::DriveType::D1581:
                        model = DriveModel::D1581;
                        break;

                    case UiCommand::DriveType::D2031:
                        model = DriveModel::D2031;
                        break;

                    case UiCommand::DriveType::D4040:
                        model = DriveModel::D4040;
                        break;

                    case UiCommand::DriveType::None:
                    default:
                        break;
                }

                if (model == DriveModel::None)
                    break;

                MediaLoadResult result = media_->attachDiskImage(cmd.deviceNum, model, cmd.path, cmd.mechanism);

                if (!result.success)
                {
                    if (result.missingROM)
                        ui_.openROMManager();

                    ui_.showMediaLoadError({MediaType::Disk, cmd.path, result.error});
                }

                break;
            }

            case UiCommand::Type::AttachPRG:
                if (media_)
                {
                    media_->setPrgPath(cmd.path);
                    MediaLoadResult result = media_->attachPRGImage(MediaManager::PRGLoadMode::Standalone);

                    if (!result.success)
                        ui_.showMediaLoadError({MediaType::Program, cmd.path, result.error});
                }
                break;

            case UiCommand::Type::AttachPRGWithCartridge:
                if (media_)
                {
                    media_->setPrgPath(cmd.path);
                    MediaLoadResult result = media_->attachPRGImage(MediaManager::PRGLoadMode::KeepCartridge);

                    if (!result.success)
                        ui_.showMediaLoadError({MediaType::Program, cmd.path, result.error});
                }
                break;

            case UiCommand::Type::AttachCRT:
                if (media_)
                {
                    media_->setCartPath(cmd.path);
                    MediaLoadResult result = media_->attachCRTImage();

                    if (!result.success)
                        ui_.showMediaLoadError({MediaType::Cartridge, cmd.path, result.error});
                }
                break;

            case UiCommand::Type::AttachT64:
            {
                MediaLoadResult result = MediaLoadResult::fail("Media manager unavailable.");

                if (media_)
                {
                    media_->setTapePath(cmd.path);
                    result = media_->attachT64Image();
                }

                if (!result.success)
                    ui_.showMediaLoadError({MediaType::Tape, cmd.path, result.error, MediaOperation::Load});

                break;
            }

            case UiCommand::Type::AttachRawTape:
                if (media_)
                {
                    media_->setTapePath(cmd.path);

                    if (!media_->attachRawTapeImage())
                    {
                        ui_.showMediaLoadError({
                            MediaType::Tape,
                            cmd.path,
                            "The cassette image is invalid, corrupted, "
                            "or uses an unsupported format."
                        });
                    }
                }
                break;

            case UiCommand::Type::SelectT64Entry:
            {
                if (!media_ || !media_->selectT64Entry(cmd.t64EntryIndex))
                    reportPeripheralError(MediaType::Tape, "Unable to select T64 directory entry.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::LoadT64Entry:
            {
                const MediaLoadResult result = media_ ? media_->queueSelectedT64Entry() : MediaLoadResult::fail("Media manager unavailable.");

                if (!result.success)
                    reportPeripheralError(MediaType::Tape, result.error, MediaOperation::Load);

                break;
            }

            case UiCommand::Type::AttachVirtualModem:
            {
                expansionManager_.attachVirtualModem();

                if (!expansionManager_.isVirtualModemAttached())
                    reportPeripheralError(MediaType::Modem, "Unable to attach virtual modem.", MediaOperation::Attach);

                break;
            }

            case UiCommand::Type::DetachVirtualModem:
            {
                expansionManager_.detachVirtualModem();

                if (expansionManager_.isVirtualModemAttached())
                    reportPeripheralError(MediaType::Modem, "Unable to detach virtual modem.", MediaOperation::Detach);

                break;
            }

            case UiCommand::Type::SetRS232Baud:
            {
                expansionManager_.setRS232Baud(cmd.rs232Baud);

                if (expansionManager_.getRS232Baud() != cmd.rs232Baud)
                    reportPeripheralError(MediaType::Modem, "Unable to set RS-232 baud rate.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::EnableSwiftLink:
            {
                expansionManager_.enableSwiftLink();

                if (!expansionManager_.isSwiftLinkEnabled())
                    reportPeripheralError(MediaType::SwiftLink, "Unable to enable SwiftLink.", MediaOperation::Enable);

                break;
            }

            case UiCommand::Type::DisableSwiftLink:
            {
                expansionManager_.disableSwiftLink();

                if (expansionManager_.isSwiftLinkEnabled())
                    reportPeripheralError(MediaType::SwiftLink, "Unable to disable SwiftLink.", MediaOperation::Disable);

                break;
            }

            case UiCommand::Type::SetSwiftLinkBaseAddress:
            {
                expansionManager_.setSwiftLinkBaseAddress(cmd.swiftLinkBaseAddress);

                if (expansionManager_.getSwiftLinkBaseAddress() != cmd.swiftLinkBaseAddress)
                    reportPeripheralError(MediaType::SwiftLink, "Unable to change SwiftLink base address.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::AttachSwiftLinkVirtualModem:
            {
                expansionManager_.attachSwiftLinkVirtualModem();

                if (!expansionManager_.isSwiftLinkVirtualModemAttached())
                    reportPeripheralError(MediaType::SwiftLink, "Unable to attach SwiftLink virtual modem.", MediaOperation::Attach);

                break;
            }

            case UiCommand::Type::DetachSwiftLinkVirtualModem:
            {
                expansionManager_.detachSwiftLinkVirtualModem();

                if (expansionManager_.isSwiftLinkVirtualModemAttached())
                    reportPeripheralError(MediaType::SwiftLink, "Unable to detach SwiftLink virtual modem.", MediaOperation::Detach);

                break;
            }

            case UiCommand::Type::EnableTurbo232:
            {
                expansionManager_.enableTurbo232();

                if (!expansionManager_.isTurbo232Enabled())
                    reportPeripheralError(MediaType::Turbo232, "Unable to enable Turbo232.", MediaOperation::Enable);

                break;
            }

            case UiCommand::Type::DisableTurbo232:
            {
                expansionManager_.disableTurbo232();

                if (expansionManager_.isTurbo232Enabled())
                    reportPeripheralError(MediaType::Turbo232, "Unable to disable Turbo232.", MediaOperation::Disable);

                break;
            }

            case UiCommand::Type::SetTurbo232BaseAddress:
            {
                expansionManager_.setTurbo232BaseAddress(cmd.turbo232BaseAddress);

                if (expansionManager_.getTurbo232BaseAddress() != cmd.turbo232BaseAddress)
                    reportPeripheralError(MediaType::Turbo232, "Unable to change Turbo232 base address.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::AttachTurbo232VirtualModem:
            {
                expansionManager_.attachTurbo232VirtualModem();

                if (!expansionManager_.isTurbo232VirtualModemAttached())
                    reportPeripheralError(MediaType::Turbo232, "Unable to attach Turbo232 virtual modem.", MediaOperation::Attach);

                break;
            }

            case UiCommand::Type::DetachTurbo232VirtualModem:
            {
                expansionManager_.detachTurbo232VirtualModem();

                if (expansionManager_.isTurbo232VirtualModemAttached())
                    reportPeripheralError(MediaType::Turbo232, "Unable to detach Turbo232 virtual modem.", MediaOperation::Detach);

                break;
            }

            case UiCommand::Type::CreateBlankDisk:
            {
                if (!media_)
                    break;

                DriveModel model = DriveModel::None;

                switch (cmd.driveType)
                {
                    case UiCommand::DriveType::D1541:
                        model = DriveModel::D1541;
                        break;

                    case UiCommand::DriveType::D1571:
                        model = DriveModel::D1571;
                        break;

                    case UiCommand::DriveType::D1581:
                        model = DriveModel::D1581;
                        break;

                    case UiCommand::DriveType::D2031:
                        model = DriveModel::D2031;
                        break;

                    case UiCommand::DriveType::D4040:
                        model = DriveModel::D4040;
                        break;

                    case UiCommand::DriveType::None:
                    default:
                        break;
                }

                const MediaLoadResult result = media_ ? media_->createBlankDisk(cmd.deviceNum, model, cmd.path)
                    : MediaLoadResult::fail("Media manager unavailable.");

                if (!result.success)
                {
                    std::cerr
                        << "[UIBridge] Disk creation failed: "
                        << result.error << '\n';

                    if (result.missingROM)
                        ui_.openROMManager();

                    ui_.showMediaLoadError({MediaType::Disk, cmd.path, result.error, MediaOperation::Create});
                }

                break;
            }

            case UiCommand::Type::DetachDrive:
            {
                if (!media_ || !media_->detachDiskImage(cmd.deviceNum))
                {
                    reportPeripheralError(MediaType::Drive, "Unable to detach drive " + std::to_string(cmd.deviceNum) +
                        ". Pending disk changes may not have been saved.", MediaOperation::Detach);
                }

                break;
            }

            case UiCommand::Type::ResetDrive:
            {
                if (media_)
                {
                    if (!media_->resetDrive(cmd.deviceNum))
                    {
                        std::cerr
                            << "[UIBridge] Unable to reset drive "
                            << cmd.deviceNum
                            << '\n';

                        ui_.showMediaLoadError(
                        {
                            MediaType::Drive,
                            "",
                            "Unable to reset drive " + std::to_string(cmd.deviceNum) + ".",
                            MediaOperation::Reset
                        });
                    }
                }
                break;
            }

            case UiCommand::Type::AttachMPS803:
            {
                if (media_)
                {
                    MediaLoadResult result = media_->attachMPS803(cmd.deviceNum);

                    if (!result.success)
                    {
                        if (result.missingROM)
                            ui_.openROMManager();

                        ui_.showMediaLoadError({MediaType::Printer, media_->getMPS803ROM(), result.error, MediaOperation::Attach});
                    }
                }
                break;
            }

            case UiCommand::Type::DetachPrinter:
            {
                if (!media_ || !media_->detachPrinter())
                    reportPeripheralError(MediaType::Printer, "Unable to detach printer.", MediaOperation::Detach);

                break;
            }

            case UiCommand::Type::ResetPrinter:
            {
                if (!media_ || !media_->resetPrinter())
                    reportPeripheralError(MediaType::Printer, "Unable to reset printer.", MediaOperation::Reset);

                break;
            }

            case UiCommand::Type::SetPrinterOnline:
            {
                if (!media_ || !media_->setPrinterOnline(cmd.printerOnline))
                {
                    reportPeripheralError(MediaType::Printer, cmd.printerOnline ? "Unable to bring printer online."
                            : "Unable to take printer offline.", MediaOperation::Configure);
                }

                break;
            }

            case UiCommand::Type::PrinterLineFeed:
            {
                if (!media_ || !media_->printerLineFeed())
                    reportPeripheralError(MediaType::Printer, "Unable to perform printer line feed.", MediaOperation::Execute);

                break;
            }

            case UiCommand::Type::PrinterFormFeed:
            {
                if (!media_ || !media_->printerFormFeed())
                    reportPeripheralError(MediaType::Printer, "Unable to perform printer form feed.", MediaOperation::Execute);

                break;
            }

            case UiCommand::Type::PrinterClearCurrentPage:
            {
                if (!media_ || !media_->printerClearCurrentPage())
                    reportPeripheralError(MediaType::Printer, "Unable to clear current printer page.", MediaOperation::Execute);

                break;
            }

            case UiCommand::Type::PrinterClearAllPages:
            {
                if (!media_ || !media_->printerClearAllPages())
                    reportPeripheralError(MediaType::Printer, "Unable to clear all printer pages.", MediaOperation::Execute);

                break;
            }

            case UiCommand::Type::PrinterExportPNG:
            {
                if (media_)
                {
                    const auto result = media_->exportPrinterPNG(cmd.path, cmd.printerPageIndex);

                    if (!result.success)
                        ui_.showMediaLoadError({MediaType::Printer, cmd.path, result.error, MediaOperation::Save});
                }
                break;
            }

            case UiCommand::Type::PrinterExportPDF:
            {
                if (media_)
                {
                    const auto result = media_->exportPrinterPDF(cmd.path);

                    if (!result.success)
                        ui_.showMediaLoadError({MediaType::Printer, cmd.path, result.error, MediaOperation::Save});
                }
                break;
            }

            case UiCommand::Type::EjectCRT:
            {
                if (media_)
                {
                    const MediaLoadResult result = media_->detachCRTImage();

                    if (!result.success)
                    {
                        std::cerr
                            << "[UIBridge] Cartridge ejection failed: "
                            << result.error << '\n';

                        ui_.showMediaLoadError(
                        {
                            MediaType::Cartridge,
                            "",
                            result.error,
                            MediaOperation::Eject
                        });
                    }
                }
                break;
            }

            case UiCommand::Type::EjectDisk:
            {
                if (!media_ || !media_->ejectDiskImage(cmd.deviceNum, cmd.mechanism))
                {
                    reportPeripheralError(MediaType::Disk, "Unable to eject disk from drive " + std::to_string(cmd.deviceNum) +
                        ", mechanism " + std::to_string(cmd.mechanism) + ". Pending disk changes may not have been saved.",
                        MediaOperation::Eject);
                }

                break;
            }

            case UiCommand::Type::SaveState:
            {
                uiPaused_ = true;

                bool success = false;
                std::string error = "Unable to save emulator state.";

                try
                {
                    if (saveState_)
                        success = saveState_(cmd.path);
                    else
                        error = "Save state callback unavailable.";
                }
                catch (const std::exception& e)
                {
                    error = e.what();
                }
                catch (...)
                {
                    error = "Unknown exception while saving state.";
                }

                refreshPauseState();

                if (!success)
                {
                    std::cerr << "[UIBridge] Save state failed: " << error << '\n';
                    ui_.showMediaLoadError({MediaType::SaveState, cmd.path, error, MediaOperation::Save});
                }

                break;
            }

            case UiCommand::Type::LoadState:
            {
                uiPaused_ = true;

                bool success = false;
                std::string error = "Unable to load emulator state.";

                try
                {
                    if (loadState_)
                        success = loadState_(cmd.path);
                    else
                        error = "Load state callback unavailable.";
                }
                catch (const std::exception& e)
                {
                    error = e.what();
                }
                catch (...)
                {
                    error = "Unknown exception while loading state.";
                }

                refreshPauseState();

                if (!success)
                {
                    std::cerr << "[UIBridge] Load state failed: " << error << '\n';
                    ui_.showMediaLoadError({MediaType::SaveState, cmd.path, error, MediaOperation::Load});
                }

                break;
            }

            case UiCommand::Type::WarmReset:
            {
                const MediaLoadResult result = warmReset_
                    ? warmReset_()
                    : MediaLoadResult::fail("Warm reset callback unavailable.");

                if (!result.success)
                {
                    std::cerr << "[UIBridge] Warm reset failed: "
                              << result.error << '\n';

                    ui_.showMediaLoadError({
                        MediaType::System,
                        "",
                        "Warm reset failed: " + result.error,
                        MediaOperation::Reset
                    });
                }

                break;
            }

            case UiCommand::Type::ColdReset:
            {
                const MediaLoadResult result = coldReset_
                    ? coldReset_()
                    : MediaLoadResult::fail("Cold reset callback unavailable.");

                if (!result.success)
                {
                    std::cerr << "[UIBridge] Cold reset failed: "
                              << result.error << '\n';

                    ui_.showMediaLoadError({
                        MediaType::System,
                        "",
                        "Cold reset failed: " + result.error,
                        MediaOperation::Reset
                    });
                }

                break;
            }

            case UiCommand::Type::SetPAL:
                if (setVideoMode_) setVideoMode_("PAL");
                break;

            case UiCommand::Type::SetNTSC:
                if (setVideoMode_) setVideoMode_("NTSC");
                break;

            case UiCommand::Type::TogglePause:
                manualPaused_ = !manualPaused_;
                refreshPauseState();
                break;

           case UiCommand::Type::ToggleJoy1:
                if (input_) input_->setJoystickAttached(1, !input_->isJoy1Attached());
                break;

            case UiCommand::Type::ToggleJoy2:
                if (input_) input_->setJoystickAttached(2, !input_->isJoy2Attached());
                break;

            case UiCommand::Type::ToggleLightPen:
                if (input_) input_->setLightPenAttached(1, !input_->isLightPenAttached());
                break;

            case UiCommand::Type::TogglePaddles1:
                if (input_) input_->setPaddlesAttached(0, !input_->isPaddles1Attached());
                break;

            case UiCommand::Type::TogglePaddles2:
                if (input_) input_->setPaddlesAttached(1, !input_->isPaddles2Attached());
                break;

            case UiCommand::Type::ToggleMouse1:
                if (input_)
                    input_->setMouseAttached(1, !input_->isMouse1Attached());
                break;

            case UiCommand::Type::ToggleMouse2:
                if (input_)
                    input_->setMouseAttached(2, !input_->isMouse2Attached());
                break;

            case UiCommand::Type::SetActiveMousePort:
                if (input_)
                    input_->setActiveMousePort(cmd.mousePort);
                break;

            case UiCommand::Type::SetMouseSensitivity:
                if (input_)
                    input_->setMouseSensitivity(cmd.mouseSensitivity);
                break;

            case UiCommand::Type::AssignPad1ToPort1:
                if (input_ && input_->getPad1()) input_->assignPadToPort(input_->getPad1(), 1);
                break;

            case UiCommand::Type::AssignPad1ToPort2:
                if (input_ && input_->getPad1()) input_->assignPadToPort(input_->getPad1(), 2);
                break;

            case UiCommand::Type::AssignPad2ToPort1:
                if (input_ && input_->getPad2()) input_->assignPadToPort(input_->getPad2(), 1);
                break;

            case UiCommand::Type::AssignPad2ToPort2:
                if (input_ && input_->getPad2()) input_->assignPadToPort(input_->getPad2(), 2);
                break;

            case UiCommand::Type::SetCartSwitch:
                if (media_) media_->setCartSwitch(cmd.switchIndex, cmd.switchPos);
                break;

            case UiCommand::Type::LoadIDE64Image:
                if (media_)
                {
                    const bool ok = media_->loadIDE64Image(cmd.ide64DeviceIndex, cmd.path, cmd.ide64ReadOnly);

                    if (!ok)
                    {
                        ui_.showMediaLoadError({
                            MediaType::IDE64,
                            cmd.path,
                            "Unable to load the IDE64 disk image. "
                            "The image may be invalid, inaccessible, "
                            "or incompatible with the IDE64 device.",
                            MediaOperation::Load
                        });
                    }
                }
                break;

            case UiCommand::Type::CreateIDE64Image:
                if (media_)
                {
                    const bool ok = media_->createIDE64Image(cmd.ide64DeviceIndex, cmd.path, cmd.ide64Sectors);

                    if (!ok)
                    {
                        ui_.showMediaLoadError({
                            MediaType::IDE64,
                            cmd.path,
                            "Unable to create the IDE64 disk image. "
                            "Check the destination path, available disk space, "
                            "and whether the file already exists.",
                            MediaOperation::Create
                        });
                    }
                }
                break;

            case UiCommand::Type::SaveIDE64Image:
                if (media_)
                {
                    if (!media_->saveIDE64Image(cmd.ide64DeviceIndex))
                    {
                        ui_.showMediaLoadError({
                            MediaType::IDE64,
                            "",
                            "Unable to save the IDE64 disk image. "
                            "The image may be read-only or its destination unavailable.",
                            MediaOperation::Save
                        });
                    }
                }
                break;

            case UiCommand::Type::EjectIDE64Image:
                if (media_)
                {
                    if (!media_->ejectIDE64Image(cmd.ide64DeviceIndex))
                    {
                        ui_.showMediaLoadError({
                            MediaType::IDE64,
                            "",
                            "Unable to eject the IDE64 disk image. "
                            "The device may not have an image mounted "
                            "or pending changes could not be saved.",
                            MediaOperation::Eject
                        });
                    }
                }
                break;

            case UiCommand::Type::PressButton:
                if (media_) media_->pressButton(cmd.buttonIndex);
                break;

            case UiCommand::Type::ClearPort1Pad:
                if (input_) input_->clearPortPad(1);
                break;

            case UiCommand::Type::ClearPort2Pad:
                if (input_) input_->clearPortPad(2);
                break;

            case UiCommand::Type::SwapPortPads:
                if (input_) input_->swapPortPads();
                break;

            case UiCommand::Type::CassPlay:
                if (media_) media_->tapePlay();
                break;

            case UiCommand::Type::CassStop:
                if (media_) media_->tapeStop();
                break;

            case UiCommand::Type::CassRewind:
                if (media_) media_->tapeRewind();
                break;

            case UiCommand::Type::CassFastForward:
                if (media_)
                    media_->tapeFastForward();
                break;

            case UiCommand::Type::CassEject:
                if (media_) media_->tapeEject();
                break;

            case UiCommand::Type::SetSIDMuted:
            {
                if (!setSIDMuted_ || !setSIDMuted_(cmd.sidId, cmd.sidMuted))
                    reportSIDError(cmd.sidId, "Unable to change mute setting.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::SetSIDVolume:
            {
                if (!setSIDVolume_ || !setSIDVolume_(cmd.sidId, cmd.sidVolume))
                    reportSIDError(cmd.sidId, "Unable to change volume.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::SetSIDPanning:
            {
                if (!setSIDPanning_ || !setSIDPanning_(cmd.sidId, cmd.sidPanning))
                    reportSIDError(cmd.sidId, "Unable to change stereo panning.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::SetSIDEnabled:
            {
                if (!setSIDEnabled_ || !setSIDEnabled_(cmd.sidId, cmd.sidEnabled))
                {
                    reportSIDError(cmd.sidId, cmd.sidEnabled ? "Unable to enable SID chip." : "Unable to disable SID chip.",
                        cmd.sidEnabled ? MediaOperation::Enable : MediaOperation::Disable);
                }

                break;
            }

            case UiCommand::Type::SetSIDModel:
            {
                if (!setSIDChipModel_ || !setSIDChipModel_(cmd.sidId, cmd.sid8580))
                    reportSIDError(cmd.sidId, "Unable to change SID chip model.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::SetSIDAddress:
            {
                if (!setSIDAddress_ || !setSIDAddress_(cmd.sidId, cmd.sidBaseAddress))
                    reportSIDError(cmd.sidId, "Unable to change SID base address.", MediaOperation::Configure);

                break;
            }

            case UiCommand::Type::AddSID:
            {
                if (!addSID_ || !addSID_(cmd.sidId, cmd.sidBaseAddress, cmd.sid8580))
                    reportSIDError(cmd.sidId, "Unable to add SID chip.", MediaOperation::Attach);

                break;
            }

            case UiCommand::Type::RemoveSID:
            {
                if (!removeSID_ || !removeSID_(cmd.sidId))
                    reportSIDError(cmd.sidId, "Unable to remove SID chip.", MediaOperation::Detach);

                break;
            }

            case UiCommand::Type::SetREU:
            {
                const bool detach = cmd.reuModel == REUModel::None;

                MediaLoadResult result;

                try
                {
                    if (!media_)
                        result = MediaLoadResult::fail("Media manager unavailable.");
                    else
                        result = detach ? media_->detachREU() : media_->attachREU(cmd.reuModel);
                }
                catch (const std::exception& e)
                {
                    result = MediaLoadResult::fail(e.what());
                }

                if (!result.success)
                    reportPeripheralError(MediaType::REU, result.error, detach ? MediaOperation::Detach : MediaOperation::Attach);

                break;
            }

            case UiCommand::Type::EnterMonitor:
                if (enterMonitor_) enterMonitor_();
                break;

            case UiCommand::Type::StepInstruction:
                if (stepInstruction_) stepInstruction_();
                break;

            case UiCommand::Type::Quit:
                requestQuit();
                break;

            default:
                break;
        }
    }

    refreshPauseState();
}

void UIBridge::toggleManualPause()
{
    manualPaused_ = !manualPaused_;
    refreshPauseState();
}

void UIBridge::setManualPause(bool paused)
{
    manualPaused_ = paused;
    refreshPauseState();
}

bool UIBridge::requestQuit()
{
    // Refuse shutdown if pending disk data cannot be saved.
    if (media_)
    {
        const MediaLoadResult result = media_->flushAndSaveMedia();

        if (!result.success)
        {
            std::cerr
                << "[UIBridge] Cannot quit: "
                << result.error << '\n';

            ui_.showMediaLoadError(
            {
                MediaType::System,
                "",
                result.error,
                MediaOperation::Shutdown
            });

            return false;
        }
    }

    running_ = false;
    return true;
}

void UIBridge::reportSIDError(uint8_t id, const std::string& reason, MediaOperation operation)
{
    const std::string message = "SID ID " + std::to_string(id) + ": " + reason;

    std::cerr << "[UIBridge] " << message << '\n';

    ui_.showMediaLoadError({MediaType::SID, "", message, operation});
}

void UIBridge::reportPeripheralError(MediaType type, const std::string& reason, MediaOperation operation)
{
    std::cerr << "[UIBridge] " << reason << '\n';

    ui_.showMediaLoadError({type, "", reason, operation});
}
