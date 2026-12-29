// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cmath>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include "EmulatorUI.h"
#include "Common/SHA256.h"

namespace
{
    uint32_t getDriveModelMechanismCount(UiCommand::DriveType type)
    {
        switch (type)
        {
            case UiCommand::DriveType::D1541:
            case UiCommand::DriveType::D1571:
            case UiCommand::DriveType::D1581:
            case UiCommand::DriveType::D2031:
                return 1;

            case UiCommand::DriveType::D4040:
                return 2;

            case UiCommand::DriveType::None:
            default:
                return 0;
        }
    }
}

EmulatorUI::EmulatorUI() :
    fileDialogOpen_(false),
    pendingIDE64DeviceIndex_(0),
    pendingIDE64ReadOnly_(false),
    pendingIDE64Sectors_(0),
    pendingDevice_(8),
    pendingDriveType_(UiCommand::DriveType::D1541),
    pendingMechanism_(0),
    keyboardShortcutsOpen(false),
    mediaErrorActive_(false),
    printerPreviewOpen(false),
    printerPreviewPage(0),
    printerPreviewZoom(1.0f),
    printerPreviewTexture(nullptr),
    printerTextureWidth(0),
    printerTextureHeight(0),
    printerTexturePage(0),
    printerFollowCurrentPage(true),
    pendingPrinterPageIndex_(0),
    newSIDAddress_(0xD420),
    newSIDModel_(1),
    showDebugger_(false)
{
    fileDlg.open = false;
    fileDlg.currentDir = std::filesystem::current_path();
}

EmulatorUI::~EmulatorUI() = default;

void EmulatorUI::draw(SDL_Renderer* renderer)
{
    MediaViewState snapshot;
    {
        std::lock_guard<std::mutex> lock(viewMutex_);
        snapshot = view_;
    }

    installMenu(snapshot);
    drawDriveStatus(snapshot);
    drawPrinterPreview(snapshot, renderer);
    drawDebugger(snapshot);

    // Display the next queued error when no error is active.
    if (!mediaErrorActive_ && !mediaErrorQueue_.empty())
    {
        mediaError = std::move(mediaErrorQueue_.front());
        mediaErrorQueue_.pop_front();

        mediaErrorActive_ = true;

        ImGui::OpenPopup("Emulator Error");
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    const float dialogWidth = std::max(1.0f, std::min(850.0f, viewport->WorkSize.x - 40.0f));
    const float dialogHeight = std::max(1.0f, std::min(400.0f, viewport->WorkSize.y - 40.0f));

    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    ImGui::SetNextWindowSize(ImVec2(dialogWidth, dialogHeight), ImGuiCond_Always);

    if (ImGui::BeginPopupModal("Emulator Error", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse))
    {
        const char* typeName = mediaTypeName(mediaError.type);

        if (mediaError.type == MediaType::Printer)
        {
            if (mediaError.operation == MediaOperation::Save)
                ImGui::Text("Printer output could not be exported.");
            else
                ImGui::Text("Printer could not be %s.", mediaOperationName(mediaError.operation));
        }
        else
            ImGui::Text("%s could not be %s.", typeName, mediaOperationName(mediaError.operation));

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Only display a file path when one is available.
        if (!mediaError.path.empty())
        {
            ImGui::TextUnformatted("File:");

            ImGui::TextWrapped("%s", mediaError.path.c_str());

            ImGui::Spacing();
            ImGui::Spacing();
        }

        // Specific error message
        ImGui::TextUnformatted("Reason:");
        ImGui::TextWrapped("%s", mediaError.reason.c_str());

        if (!mediaErrorQueue_.empty())
        {
            ImGui::Spacing();
            ImGui::TextDisabled("Additional pending errors: %zu", mediaErrorQueue_.size());
        }

        // Footer dimensions
        const float buttonWidth = 140.0f;
        const float buttonHeight = 32.0f;
        const ImGuiStyle& style = ImGui::GetStyle();

        // Leave room for the separator, spacing and button.
        const float footerHeight = buttonHeight + ImGui::GetFrameHeightWithSpacing() + style.WindowPadding.y;
        const float footerY = ImGui::GetWindowHeight() - style.WindowPadding.y - footerHeight;

        // Move down only if enough space remains.
        if (ImGui::GetCursorPosY() < footerY)
            ImGui::SetCursorPosY(footerY);

        ImGui::Separator();
        ImGui::Spacing();

        // Center OK button
        const float availableWidth = ImGui::GetContentRegionAvail().x;

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (availableWidth - buttonWidth) * 0.5f));

        if (ImGui::Button("OK", ImVec2(buttonWidth, buttonHeight)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            mediaErrorActive_ = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

std::vector<UiCommand> EmulatorUI::consumeCommands()
{
    std::lock_guard<std::mutex> lock(outMutex_);
    auto tmp = std::move(out_);
    out_.clear();
    return tmp;
}

void EmulatorUI::setMediaViewState(const MediaViewState & s)
{
    std::lock_guard<std::mutex> lock(viewMutex_);
    view_ = s;
}

void EmulatorUI::push(UiCommand::Type t, std::string path, int deviceNum, UiCommand::DriveType driveType)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = t;
    c.path = std::move(path);
    c.deviceNum = deviceNum;
    c.driveType = driveType;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushSetCartSwitch(uint32_t switchIndex, uint32_t switchPos)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::SetCartSwitch;
    c.switchIndex = switchIndex;
    c.switchPos = switchPos;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushCartButton(uint32_t buttonIndex)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::PressButton;
    c.buttonIndex = buttonIndex;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushLoadIDE64Image(uint32_t deviceIndex, const std::string path, bool readOnly)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::LoadIDE64Image;
    c.ide64DeviceIndex = deviceIndex;
    c.path = path;
    c.ide64ReadOnly = readOnly;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushCreateIDE64Image(uint32_t deviceIndex, const std::string path, uint32_t sectors)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::CreateIDE64Image;
    c.ide64DeviceIndex = deviceIndex;
    c.path = path;
    c.ide64Sectors = sectors;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushSaveIDE64Image(uint32_t deviceIndex)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::SaveIDE64Image;
    c.ide64DeviceIndex = deviceIndex;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushEjectIDE64Image(uint32_t deviceIndex)
{
    std::lock_guard<std::mutex> lock(outMutex_);
    UiCommand c;
    c.type = UiCommand::Type::EjectIDE64Image;
    c.ide64DeviceIndex = deviceIndex;
    out_.push_back(std::move(c));
}

void EmulatorUI::pushSelectT64Entry(size_t index)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;
    c.type = UiCommand::Type::SelectT64Entry;
    c.t64EntryIndex = index;

    out_.push_back(std::move(c));
}

void EmulatorUI::pushSetRS232Baud(uint32_t baud)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;
    c.type = UiCommand::Type::SetRS232Baud;
    c.rs232Baud = baud;

    out_.push_back(std::move(c));
}

void EmulatorUI::pushSetREU(REUModel model)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;
    c.type = UiCommand::Type::SetREU;
    c.reuModel = model;

    out_.push_back(std::move(c));
}

void EmulatorUI::pushSetActiveMousePort(int port)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;
    c.type = UiCommand::Type::SetActiveMousePort;
    c.mousePort = port;

    out_.push_back(std::move(c));
}

void EmulatorUI::pushSetMouseSensitivity(float sensitivity)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;
    c.type = UiCommand::Type::SetMouseSensitivity;
    c.mouseSensitivity = sensitivity;

    out_.push_back(std::move(c));
}

void EmulatorUI::startFileDialog(const char* title, std::initializer_list<const char*> exts, UiCommand::Type type)
{
    fileDlg.title = title ? title : "";

    fileDlg.allowedExtensions.clear();
    for (auto e : exts)
        fileDlg.allowedExtensions.emplace_back(e);

    fileDlg.selectedEntry.clear();
    fileDlg.fileName.clear();
    fileDlg.error.clear();

    fileDlg.allowOverwrite = false;
    fileDlg.mode = FileDialog::Mode::OpenExisting;
    fileDlg.open = true;

    pendingType_ = type;
}

void EmulatorUI::startSaveFileDialog(const char* title, std::initializer_list<const char*> exts, UiCommand::Type type, bool allowOverwrite)
{
    fileDlg.title = title ? title : "";

    fileDlg.allowedExtensions.clear();
    for (auto e : exts)
        fileDlg.allowedExtensions.emplace_back(e);

    fileDlg.selectedEntry.clear();
    fileDlg.fileName.clear();
    fileDlg.error.clear();

    fileDlg.allowOverwrite = allowOverwrite;
    fileDlg.mode = FileDialog::Mode::SaveAs;
    fileDlg.open = true;

    pendingType_ = type;
}

void EmulatorUI::startDiskFileDialog(int deviceNum, UiCommand::DriveType driveType, uint32_t mechanism)
{
    pendingType_       = UiCommand::Type::AttachDisk;
    pendingDevice_     = deviceNum;
    pendingDriveType_  = driveType;
    pendingMechanism_  = mechanism;

    // Filter by drive type
    switch (driveType)
    {
        case UiCommand::DriveType::D1541:
            startFileDialog("Select D64/G64/NIB Image (1541)", { ".d64", ".g64", ".nib" }, UiCommand::Type::AttachDisk);
            break;

        case UiCommand::DriveType::D1571:
            startFileDialog("Select D64/G64/G&1/NIB/D71 Image (1571)", { ".d64", ".g64", ".g71", ".nib", ".d71" }, UiCommand::Type::AttachDisk);
            break;

        case UiCommand::DriveType::D1581:
            startFileDialog("Select D81 Image (1581)", { ".d81" }, UiCommand::Type::AttachDisk);
            break;

        case UiCommand::DriveType::D2031:
            startFileDialog("Select D64/G64/NIB Image (2031)", { ".d64", ".g64", ".nib" }, UiCommand::Type::AttachDisk);
            break;

        case UiCommand::DriveType::D4040:
            startFileDialog("Select D64 Image (4040)", { ".d64" }, UiCommand::Type::AttachDisk);
            break;

        case UiCommand::DriveType::None:
        default:
            return;
    }
}

void EmulatorUI::startIDE64LoadImageDialog(uint32_t deviceIndex, bool readOnly)
{
    pendingIDE64DeviceIndex_ = deviceIndex;
    pendingIDE64ReadOnly_ = readOnly;

    startFileDialog("Select IDE64 Image", { ".hdd", ".img", ".bin" }, UiCommand::Type::LoadIDE64Image);
}

void EmulatorUI::startIDE64CreateImageDialog(uint32_t deviceIndex)
{
    pendingIDE64DeviceIndex_ = deviceIndex;
    pendingIDE64Sectors_ = 65536; // 32 MB at 512 bytes/sector

    startSaveFileDialog("Create IDE64 Image", { ".hdd" }, UiCommand::Type::CreateIDE64Image, false);
}

void EmulatorUI::startCreateBlankDiskDialog(int deviceNum, UiCommand::DriveType driveType)
{
    pendingType_      = UiCommand::Type::CreateBlankDisk;
    pendingDevice_    = deviceNum;
    pendingDriveType_ = driveType;

    switch (driveType)
    {
        case UiCommand::DriveType::D1541:
            startSaveFileDialog("Create Blank D64 Image (1541)",
                                { ".d64" },
                                UiCommand::Type::CreateBlankDisk,
                                false);
            break;

        case UiCommand::DriveType::D1571:
            startSaveFileDialog("Create Blank D71 Image (1571)",
                                { ".d71" },
                                UiCommand::Type::CreateBlankDisk,
                                false);
            break;

        case UiCommand::DriveType::D1581:
            startSaveFileDialog("Create Blank D81 Image (1581)",
                                { ".d81" },
                                UiCommand::Type::CreateBlankDisk,
                                false);
            break;

        case UiCommand::DriveType::D2031:
            startSaveFileDialog("Create Blank D64 Image (2031)",
                                { ".d64" },
                                UiCommand::Type::CreateBlankDisk,
                                false);
            break;

        case UiCommand::DriveType::D4040:
            startSaveFileDialog("Create Blank D64 Image (4040)",
                                { ".d64" },
                                UiCommand::Type::CreateBlankDisk,
                                false);
            break;

        case UiCommand::DriveType::None:
        default:
            return;
    }
}

void EmulatorUI::drawFileDialog()
{
    if (!fileDlg.open)
        return;

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 workPos  = vp->WorkPos;
    ImVec2 workSize = vp->WorkSize;

    const float margin = 24.0f;

    ImVec2 desired(760.0f, 520.0f);
    desired.x = std::min(desired.x, workSize.x - margin * 2.0f);
    desired.y = std::min(desired.y, workSize.y - margin * 2.0f);

    ImVec2 center(workPos.x + workSize.x * 0.5f,
                  workPos.y + workSize.y * 0.5f);

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(desired, ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(420, 260),
        ImVec2(workSize.x - margin * 2.0f,
               workSize.y - margin * 2.0f)
    );

    const char* windowTitle =
        fileDlg.title.empty() ? "Select File" : fileDlg.title.c_str();

    if (!ImGui::Begin(windowTitle, &fileDlg.open))
    {
        ImGui::End();
        return;
    }

    namespace fs = std::filesystem;

    auto openPath = [this](const fs::path& path)
    {
        try
        {
            if (fs::is_directory(path))
            {
                fileDlg.currentDir = path;
                fileDlg.selectedEntry.clear();
                fileDlg.fileName.clear();
                fileDlg.error.clear();
                return;
            }

            if (!isAllowedByExtension(path))
            {
                fileDlg.error = "File type not allowed for this action.";
                return;
            }

            emitChosenPath(path);
        }
        catch (const std::exception& e)
        {
            fileDlg.error = e.what();
        }
    };

    auto chooseSavePath = [this](const fs::path& path)
    {
        try
        {
            if (fs::is_directory(path))
                return;

            fileDlg.fileName = path.filename().string();
            fileDlg.error.clear();

            if (!isAllowedByExtension(path))
            {
                fileDlg.error = "File type not allowed for this action.";
                return;
            }

            if (!fileDlg.allowOverwrite)
                return;

            emitChosenPath(path);
        }
        catch (const std::exception& e)
        {
            fileDlg.error = e.what();
        }
    };

    auto goUp = [this]()
    {
        auto parent = fileDlg.currentDir.parent_path();

        if (!parent.empty())
        {
            fileDlg.currentDir = parent;
            fileDlg.selectedEntry.clear();
            fileDlg.fileName.clear();
            fileDlg.error.clear();
        }
    };

    ImGui::TextUnformatted(fileDlg.currentDir.string().c_str());
    ImGui::Separator();

    float reserve = 0.0f;
    reserve += ImGui::GetFrameHeightWithSpacing();
    reserve += ImGui::GetTextLineHeightWithSpacing();

    bool saveRequestedByEnter = false;

    if (fileDlg.mode == FileDialog::Mode::SaveAs)
    {
        reserve += ImGui::GetTextLineHeightWithSpacing();
        reserve += ImGui::GetFrameHeightWithSpacing();
        reserve += ImGui::GetStyle().ItemSpacing.y;
    }

    ImGui::BeginChild("##file_list", ImVec2(0, -reserve), true);

    std::vector<fs::directory_entry> entries;

    try
    {
        for (const auto& entry : fs::directory_iterator(fileDlg.currentDir))
            entries.push_back(entry);

        std::sort(entries.begin(), entries.end(),
                  [](const fs::directory_entry& a,
                     const fs::directory_entry& b)
                  {
                      bool ad = a.is_directory();
                      bool bd = b.is_directory();

                      if (ad != bd)
                          return ad;

                      return a.path().filename().string() <
                             b.path().filename().string();
                  });
    }
    catch (const std::exception& e)
    {
        fileDlg.error = e.what();
    }

    {
        ImGuiSelectableFlags flags = ImGuiSelectableFlags_AllowDoubleClick;

        bool clicked = ImGui::Selectable("..", false, flags);
        bool doubleClicked =
            ImGui::IsItemHovered() &&
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

        if (clicked)
        {
            fileDlg.selectedEntry.clear();
            fileDlg.error.clear();
        }

        if (doubleClicked)
            goUp();
    }

    for (const auto& entry : entries)
    {
        const fs::path& path = entry.path();
        std::string name = path.filename().string();
        bool isDir = entry.is_directory();

        if (fileDlg.mode == FileDialog::Mode::SelectDirectory && !isDir)
            continue;

        if (!isDir && fileDlg.mode == FileDialog::Mode::OpenExisting)
        {
            if (!isAllowedByExtension(path))
                continue;
        }

        std::string label = isDir ? (name + "/") : name;
        bool selected = fileDlg.selectedEntry == name;

        ImGuiSelectableFlags flags = ImGuiSelectableFlags_AllowDoubleClick;

        bool clicked = ImGui::Selectable(label.c_str(), selected, flags);
        bool doubleClicked =
            ImGui::IsItemHovered() &&
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);

        if (clicked)
        {
            fileDlg.selectedEntry = name;
            fileDlg.error.clear();

            if (fileDlg.mode == FileDialog::Mode::SaveAs && !isDir)
                fileDlg.fileName = name;
        }

        if (doubleClicked)
        {
            fileDlg.selectedEntry = name;
            fileDlg.error.clear();

            if (isDir)
            {
                openPath(path);
            }
            else if (fileDlg.mode == FileDialog::Mode::SaveAs)
            {
                chooseSavePath(path);
            }
            else
            {
                openPath(path);
            }
        }
    }

    ImGui::EndChild();

    if (fileDlg.mode == FileDialog::Mode::SaveAs)
    {
        ImGui::Separator();
        ImGui::TextUnformatted("File name:");
        ImGui::SetNextItemWidth(-1.0f);

        saveRequestedByEnter = ImGui::InputText("##save_name", &fileDlg.fileName, ImGuiInputTextFlags_EnterReturnsTrue);
    }

    if (!fileDlg.error.empty())
        ImGui::TextColored(ImVec4(1, 0, 0, 1), "%s", fileDlg.error.c_str());

    if (ImGui::Button("Up"))
        goUp();

    ImGui::SameLine();

    if (ImGui::Button("Cancel"))
    {
        fileDlg.open = false;
        fileDlg.selectedEntry.clear();
        fileDlg.fileName.clear();
        fileDlg.error.clear();

        ImGui::End();
        return;
    }

    ImGui::SameLine();

    if (fileDlg.mode == FileDialog::Mode::SelectDirectory)
    {
        if (ImGui::Button("Select Folder"))
        {
            try
            {
                emitChosenPath(fileDlg.currentDir);
            }
            catch (const std::exception& e)
            {
                fileDlg.error = e.what();
            }
        }
    }
    else if (fileDlg.mode == FileDialog::Mode::OpenExisting)
    {
        bool hasSelection = !fileDlg.selectedEntry.empty();

        if (!hasSelection)
            ImGui::BeginDisabled();

        if (ImGui::Button("Open"))
        {
            try
            {
                fs::path p = fileDlg.currentDir / fileDlg.selectedEntry;
                openPath(p);
            }
            catch (const std::exception& e)
            {
                fileDlg.error = e.what();
            }
        }

        if (!hasSelection)
            ImGui::EndDisabled();
    }
    else
    {
        const bool hasName = !fileDlg.fileName.empty();

        if (!hasName)
            ImGui::BeginDisabled();

        const bool saveButtonClicked = ImGui::Button("Save");

        if (!hasName)
            ImGui::EndDisabled();

        const bool saveRequested =
            hasName &&
            (saveButtonClicked || saveRequestedByEnter);

        if (saveRequested)
        {
            try
            {
                fs::path outPath =
                    fileDlg.currentDir / fileDlg.fileName;

                if (!outPath.has_extension() &&
                    fileDlg.allowedExtensions.size() == 1)
                {
                    outPath += fileDlg.allowedExtensions[0];
                }

                if (!isAllowedByExtension(outPath))
                {
                    fileDlg.error =
                        "File type not allowed for this action.";
                }
                else if (fs::exists(outPath) &&
                         !fileDlg.allowOverwrite)
                {
                    fileDlg.error =
                        "File already exists. Choose a different name.";
                }
                else
                {
                    emitChosenPath(outPath);
                }
            }
            catch (const std::exception& e)
            {
                fileDlg.error = e.what();
            }
        }
    }

    ImGui::End();
}

void EmulatorUI::drawKeyboardShortcutsTable()
{
    if (ImGui::BeginTable("ShortcutsTable", 2,
        ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Shortcut");
        ImGui::TableSetupColumn("Action");
        ImGui::TableHeadersRow();

        auto addShortcut = [](const char* shortcut, const char* action)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(shortcut);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(action);
        };

        // Emulator controls
        addShortcut("F12",          "Toggle ML Monitor");
        addShortcut("Ctrl+S",       "Save Emulator State");
        addShortcut("Ctrl+L",       "Load Emulator State");
        addShortcut("Ctrl+W",       "Warm Reset");
        addShortcut("Ctrl+Shift+R", "Cold Reset");
        addShortcut("Ctrl+Space",   "Pause / Resume");

        // Joystick controls
        addShortcut("Alt+J+1",      "Attach / Detach Joystick (Port 1)");
        addShortcut("Alt+J+2",      "Attach / Detach Joystick (Port 2)");

        // Mouse controls
        addShortcut("Alt+M+1",      "Attach / Detach 1351 Mouse (Port 1)");
        addShortcut("Alt+M+2",      "Attach / Detach 1351 Mouse (Port 2)");
        addShortcut("Ctrl+M",       "Capture / Release Mouse");

        // Datasette controls
        addShortcut("Alt+P",        "Datasette Play");
        addShortcut("Alt+S",        "Datasette Stop");
        addShortcut("Alt+R",        "Datasette Rewind");
        addShortcut("Alt+F",        "Datasette Skip Forward 5 Seconds");
        addShortcut("Alt+E",        "Datasette Eject");

        // Application controls
        addShortcut("Alt+F4",       "Quit");

        ImGui::EndTable();
    }
}

void EmulatorUI::installMenu(const MediaViewState& v)
{
    static bool keyboardShortcutsRequested = false;
    static bool aboutRequested = false;

    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("Load Program..."))
            {
                startFileDialog(
                    "Select PRG/P00 Image",
                    { ".prg", ".p00" },
                    UiCommand::Type::AttachPRG);
            }

            if (ImGui::MenuItem("Load Program with Cartridge...", nullptr, false, v.cartSupportsPRGLoading))
                startFileDialog("Select PRG/P00 Image", { ".prg", ".p00" }, UiCommand::Type::AttachPRGWithCartridge);

            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Load a program while preserving a compatible " "cartridge environment, such as IDE64.");

            ImGui::Separator();

            if (ImGui::BeginMenu("Disk"))
            {
                drawDriveDiskMenu(v, 8);
                drawDriveDiskMenu(v, 9);
                drawDriveDiskMenu(v, 10);
                drawDriveDiskMenu(v, 11);

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Datasette"))
            {
                if (ImGui::MenuItem("Load T64 image..."))
                    startFileDialog("Select T64 image", { ".t64" }, UiCommand::Type::AttachT64);

                if (ImGui::MenuItem("Insert DMP/TAP image..."))
                    startFileDialog("Select DMP/TAP image", { ".dmp", ".tap" }, UiCommand::Type::AttachRawTape);

                if (v.t64Attached && !v.t64Entries.empty())
                {
                    ImGui::Separator();

                    if (ImGui::BeginMenu("T64 Entries"))
                    {
                        for (const auto& entry : v.t64Entries)
                        {
                            const bool selected = entry.index == v.selectedT64Entry;
                            std::string label = std::to_string(entry.index) + ": " + entry.filename;

                            if (ImGui::MenuItem(label.c_str(), nullptr, selected))
                            {
                                pushSelectT64Entry(entry.index);
                                push(UiCommand::Type::LoadT64Entry);
                            }
                        }

                        ImGui::EndMenu();
                    }
                }

                if (ImGui::BeginMenu("Cassette Control"))
                {
                    if (ImGui::MenuItem("Play", "Alt+P", false, v.tapeAttached))
                        push(UiCommand::Type::CassPlay);

                    if (ImGui::MenuItem("Stop", "Alt+S", false, v.tapeAttached))
                        push(UiCommand::Type::CassStop);

                    if (ImGui::MenuItem("Rewind", "Alt+R", false, v.tapeAttached))
                        push(UiCommand::Type::CassRewind);

                    if (ImGui::MenuItem("Skip Forward 5s", "Alt+F", false, v.tapeAttached))
                        push(UiCommand::Type::CassFastForward);

                    if (ImGui::MenuItem("Eject", "Alt+E", false, v.tapeAttached))
                        push(UiCommand::Type::CassEject);

                    ImGui::EndMenu();
                }

                ImGui::Separator();

                ImGui::Text("Transport: %s", v.tapePlaying ? "Play" : "Stop");
                ImGui::Text("Motor: %s", v.tapeMotorOn ? "On" : "Off");

                const double tapeClock = v.pal ? 985248.0 : 1022727.0;

                const double tapeSeconds = static_cast<double>(v.tapePosition) / tapeClock;
                const double totalTapeSeconds = static_cast<double>(v.tapeTotalCycles) / tapeClock;

                const int minutes = static_cast<int>(tapeSeconds) / 60;
                const double seconds = std::fmod(tapeSeconds, 60.0);
                const int totalMinutes = static_cast<int>(totalTapeSeconds) / 60;
                const double totalSeconds = std::fmod(totalTapeSeconds, 60.0);

                ImGui::Text("Position: %02d:%04.1f / %02d:%04.1f", minutes, seconds, totalMinutes, totalSeconds);

                const float progressFraction = (v.tapeTotalCycles > 0) ? static_cast<float>(static_cast<double>(v.tapePosition) /
                            static_cast<double>(v.tapeTotalCycles)) : 0.0f;

                const float clampedProgress = std::clamp(progressFraction, 0.0f, 1.0f);
                char progressLabel[32];

                std::snprintf(progressLabel, sizeof(progressLabel), "%.1f%%", clampedProgress * 100.0f);

                ImGui::ProgressBar(clampedProgress, ImVec2(-1.0f, 0.0f), progressLabel);

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Cartridge"))
            {
                if (ImGui::MenuItem("Insert Cartridge image..."))
                    startFileDialog("Select CRT Image", { ".crt" }, UiCommand::Type::AttachCRT);

                if (ImGui::MenuItem("Eject Cartridge...", nullptr, false, v.cartAttached))
                    push(UiCommand::Type::EjectCRT);

                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Quit", "Alt+F4")) push(UiCommand::Type::Quit);

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Input"))
        {
            // Joystick attachment
            if (ImGui::MenuItem("Joystick 1 Attached", "Alt+J+1", v.joy1Attached))
                push(UiCommand::Type::ToggleJoy1);

            if (ImGui::MenuItem("Joystick 2 Attached", "Alt+J+2", v.joy2Attached))
                push(UiCommand::Type::ToggleJoy2);

            ImGui::Separator();

            // Light pen attachment
            if (ImGui::MenuItem("Light Pen Port 1 Attached", nullptr, v.lightPenAttached))
                push(UiCommand::Type::ToggleLightPen);

            ImGui::Separator();

            // Paddle attachment
            if (ImGui::MenuItem("Paddles Port 1 Attached", nullptr, v.paddles1Attached))
                push(UiCommand::Type::TogglePaddles1);

            if (ImGui::MenuItem("Paddles Port 2 Attached", nullptr, v.paddles2Attached))
                push(UiCommand::Type::TogglePaddles2);

            ImGui::Separator();

            // Commodore 1351 mouse
            drawMouseMenu(v);

            ImGui::Separator();

            // Gamepad routing
            ImGui::TextUnformatted("Gamepad Routing");

            ImGui::Text("Pad1: %s", v.pad1Name.c_str());
            ImGui::Text("Pad2: %s", v.pad2Name.c_str());

            if (ImGui::MenuItem("Assign Pad1 -> Port 1"))
                push(UiCommand::Type::AssignPad1ToPort1);

            if (ImGui::MenuItem("Assign Pad1 -> Port 2"))
                push(UiCommand::Type::AssignPad1ToPort2);

            if (ImGui::MenuItem("Assign Pad2 -> Port 1"))
                push(UiCommand::Type::AssignPad2ToPort1);

            if (ImGui::MenuItem("Assign Pad2 -> Port 2"))
                push(UiCommand::Type::AssignPad2ToPort2);

            if (ImGui::MenuItem("Clear Port 1 Pad"))
                push(UiCommand::Type::ClearPort1Pad);

            if (ImGui::MenuItem("Clear Port 2 Pad"))
                push(UiCommand::Type::ClearPort2Pad);

            if (ImGui::MenuItem("Swap Port 1/2 Pads"))
                push(UiCommand::Type::SwapPortPads);

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Peripheral"))
        {

            // IEC printer
            drawPrinterMenu(v);

            ImGui::Separator();

            const bool userPortActive = v.virtualModemAttached;
            const bool swiftLinkActive = v.swiftLinkEnabled;
            const bool turbo232Active = v.turbo232Enabled;
            const bool reuActive = v.reuEnabled;

            const bool canUseUserPort = !swiftLinkActive && !turbo232Active && !reuActive;
            const bool canUseSwiftLink = !userPortActive && !turbo232Active && !reuActive;
            const bool canUseTurbo232 = !userPortActive && !swiftLinkActive && !reuActive;

            //
            // User Port
            //
            if (ImGui::BeginMenu("User Port"))
            {
                if (!v.virtualModemAttached)
                {
                    if (ImGui::MenuItem("Attach Virtual Modem", nullptr, false, canUseUserPort))
                        push(UiCommand::Type::AttachVirtualModem);
                }
                else
                {
                    if (ImGui::MenuItem("Detach Virtual Modem"))
                        push(UiCommand::Type::DetachVirtualModem);
                }

                ImGui::Separator();

                if (ImGui::BeginMenu("Baud Rate", v.virtualModemAttached))
                {
                    static constexpr uint32_t baudRates[] =
                    {
                        300,
                        600,
                        1200,
                        2400,
                        4800,
                        9600,
                        19200
                    };

                    for (uint32_t baud : baudRates)
                    {
                        const bool selected = v.rs232Baud == baud;
                        const std::string label = std::to_string(baud);

                        if (ImGui::MenuItem(label.c_str(), nullptr, selected))
                            pushSetRS232Baud(baud);
                    }

                    ImGui::EndMenu();
                }

                ImGui::EndMenu();
            }

            //
            // SwiftLink
            //
            if (ImGui::BeginMenu("SwiftLink"))
            {
                if (!v.swiftLinkEnabled)
                {
                    if (ImGui::MenuItem("Enable SwiftLink", nullptr, false, canUseSwiftLink))
                        push(UiCommand::Type::EnableSwiftLink);
                }
                else
                {
                    if (ImGui::MenuItem("Disable SwiftLink"))
                        push(UiCommand::Type::DisableSwiftLink);
                }

                ImGui::Separator();

                if (ImGui::BeginMenu("Base Address", v.swiftLinkEnabled))
                {
                    const bool de00 = v.swiftLinkBaseAddress == 0xDE00;
                    const bool df00 = v.swiftLinkBaseAddress == 0xDF00;

                    if (ImGui::MenuItem("$DE00", nullptr, de00))
                    {
                        UiCommand c;
                        c.type = UiCommand::Type::SetSwiftLinkBaseAddress;
                        c.swiftLinkBaseAddress = 0xDE00;

                        std::lock_guard<std::mutex> lock(outMutex_);
                        out_.push_back(std::move(c));
                    }

                    if (ImGui::MenuItem("$DF00", nullptr, df00))
                    {
                        UiCommand c;
                        c.type = UiCommand::Type::SetSwiftLinkBaseAddress;
                        c.swiftLinkBaseAddress = 0xDF00;

                        std::lock_guard<std::mutex> lock(outMutex_);
                        out_.push_back(std::move(c));
                    }

                    ImGui::EndMenu();
                }

                ImGui::Separator();

                if (!v.swiftLinkVirtualModemAttached)
                {
                    if (ImGui::MenuItem("Attach Virtual Modem", nullptr, false, v.swiftLinkEnabled))
                        push(UiCommand::Type::AttachSwiftLinkVirtualModem);
                }
                else
                {
                    if (ImGui::MenuItem("Detach Virtual Modem"))
                        push(UiCommand::Type::DetachSwiftLinkVirtualModem);
                }

                ImGui::EndMenu();
            }

            //
            // Turbo232
            //
            if (ImGui::BeginMenu("Turbo232"))
            {
                if (!v.turbo232Enabled)
                {
                    if (ImGui::MenuItem("Enable Turbo232", nullptr, false, canUseTurbo232))
                        push(UiCommand::Type::EnableTurbo232);
                }
                else
                {
                    if (ImGui::MenuItem("Disable Turbo232"))
                        push(UiCommand::Type::DisableTurbo232);
                }

                ImGui::Separator();

                if (ImGui::BeginMenu("Base Address", v.turbo232Enabled))
                {
                    const bool de00 = v.turbo232BaseAddress == 0xDE00;
                    const bool df00 = v.turbo232BaseAddress == 0xDF00;

                    if (ImGui::MenuItem("$DE00", nullptr, de00))
                    {
                        UiCommand c;
                        c.type = UiCommand::Type::SetTurbo232BaseAddress;
                        c.turbo232BaseAddress = 0xDE00;

                        std::lock_guard<std::mutex> lock(outMutex_);
                        out_.push_back(std::move(c));
                    }

                    if (ImGui::MenuItem("$DF00", nullptr, df00))
                    {
                        UiCommand c;
                        c.type = UiCommand::Type::SetTurbo232BaseAddress;
                        c.turbo232BaseAddress = 0xDF00;

                        std::lock_guard<std::mutex> lock(outMutex_);
                        out_.push_back(std::move(c));
                    }

                    ImGui::EndMenu();
                }

                ImGui::Separator();

                if (!v.turbo232VirtualModemAttached)
                {
                    if (ImGui::MenuItem("Attach Virtual Modem", nullptr, false, v.turbo232Enabled))
                        push(UiCommand::Type::AttachTurbo232VirtualModem);
                }
                else
                {
                    if (ImGui::MenuItem("Detach Virtual Modem"))
                        push(UiCommand::Type::DetachTurbo232VirtualModem);
                }

                ImGui::EndMenu();
            }

            // REU
            if (ImGui::BeginMenu("REU"))
            {
                const bool reuAvailable =
                    !v.virtualModemAttached &&
                    !v.swiftLinkEnabled &&
                    !v.turbo232Enabled;

                if (ImGui::MenuItem("Disabled", nullptr, !v.reuEnabled))
                    pushSetREU(REUModel::None);

                ImGui::Separator();

                if (ImGui::MenuItem("Commodore 1700 - 128 KB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 128,
                                    reuAvailable))
                    pushSetREU(REUModel::Commodore1700);

                if (ImGui::MenuItem("Commodore 1764 - 256 KB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 256,
                                    reuAvailable))
                    pushSetREU(REUModel::Commodore1764);

                if (ImGui::MenuItem("Commodore 1750 - 512 KB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 512,
                                    reuAvailable))
                    pushSetREU(REUModel::Commodore1750);

                ImGui::Separator();

                if (ImGui::MenuItem("Custom 1 MB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 1024,
                                    reuAvailable))
                    pushSetREU(REUModel::Custom1M);

                if (ImGui::MenuItem("Custom 2 MB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 2048,
                                    reuAvailable))
                    pushSetREU(REUModel::Custom2M);

                if (ImGui::MenuItem("Custom 4 MB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 4096,
                                    reuAvailable))
                    pushSetREU(REUModel::Custom4M);

                if (ImGui::MenuItem("Custom 8 MB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 8192,
                                    reuAvailable))
                    pushSetREU(REUModel::Custom8M);

                if (ImGui::MenuItem("Custom 16 MB",
                                    nullptr,
                                    v.reuEnabled && v.reuSizeKB == 16384,
                                    reuAvailable))
                    pushSetREU(REUModel::Custom16M);

                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Audio"))
        {
            if (ImGui::BeginMenu("Manage SID Chips"))
            {
                ImGui::Text("Installed SIDs: %d / 8", static_cast<int>(v.sidConfigs.size()));

                ImGui::Separator();

                if (ImGui::BeginMenu("Add SID Chip", v.sidConfigs.size() < 8))
                {
                    // Find the first available secondary SID ID.
                    int availableId = -1;

                    for (int id = 1; id < 8; ++id)
                    {
                        bool occupied = false;

                        for (const auto& sid : v.sidConfigs)
                        {
                            if (sid.id == id)
                            {
                                occupied = true;
                                break;
                            }
                        }

                        if (!occupied)
                        {
                            availableId = id;
                            break;
                        }
                    }

                    // Check whether an address is already assigned.
                    auto isAddressAvailable = [&](uint16_t address)
                    {
                        for (const auto& sid : v.sidConfigs)
                        {
                            if (sid.baseAddress == address)
                                return false;
                        }

                        return true;
                    };

                    // Build the available address list.
                    std::vector<uint16_t> availableAddresses;

                    auto addAddressRange = [&](uint16_t start, uint16_t end)
                    {
                        for (uint16_t address = start; address <= end; address += 0x20)
                        {
                            if (isAddressAvailable(address))
                                availableAddresses.push_back(address);
                        }
                    };

                    addAddressRange(0xD420, 0xD7E0);
                    addAddressRange(0xDE00, 0xDEE0);
                    addAddressRange(0xDF00, 0xDFE0);

                    // Select another address if the previous one is occupied.
                    if (!availableAddresses.empty() && !isAddressAvailable(newSIDAddress_))
                        newSIDAddress_ = availableAddresses.front();

                    ImGui::Text("SID ID: %d", availableId);

                    char currentAddress[8];

                    std::snprintf(currentAddress, sizeof(currentAddress), "$%04X", static_cast<unsigned int>(newSIDAddress_));

                    ImGui::SetNextItemWidth(150.0f);

                    if (ImGui::BeginCombo("Address", currentAddress))
                    {
                        for (uint16_t address : availableAddresses)
                        {
                            char label[8];

                            std::snprintf(label, sizeof(label), "$%04X", static_cast<unsigned int>(address));

                            const bool selected = (newSIDAddress_ == address);

                            if (ImGui::Selectable(label, selected))
                                newSIDAddress_ = address;

                            if (selected)
                                ImGui::SetItemDefaultFocus();
                        }

                        ImGui::EndCombo();
                    }

                    const char* models[] =
                    {
                        "MOS6581",
                        "MOS8580"
                    };

                    ImGui::SetNextItemWidth(150.0f);
                    ImGui::Combo("Model", &newSIDModel_, models, 2);

                    ImGui::Separator();

                    ImGui::BeginDisabled(availableId < 0 || availableAddresses.empty());

                    if (ImGui::Button("Add SID"))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::AddSID;
                        c.sidId = static_cast<uint8_t>(availableId);
                        c.sidBaseAddress = newSIDAddress_;
                        c.sid8580 = (newSIDModel_ == 1);

                        out_.push_back(std::move(c));
                    }

                    ImGui::EndDisabled();

                    ImGui::EndMenu();
                }

                ImGui::Separator();

                for (const auto& sid : v.sidConfigs)
                {
                    ImGui::PushID(static_cast<int>(sid.id));

                    ImGui::Text("SID %d - $%04X", static_cast<int>(sid.id), static_cast<unsigned int>(sid.baseAddress));

                    char currentAddress[8];

                    std::snprintf(currentAddress, sizeof(currentAddress), "$%04X", static_cast<unsigned int>(sid.baseAddress));

                    ImGui::BeginDisabled(sid.id == 0);

                    ImGui::SetNextItemWidth(150.0f);

                    if (ImGui::BeginCombo("Address", currentAddress))
                    {
                        auto drawAddressRange = [&](uint16_t start, uint16_t end)
                        {
                            for (uint16_t address = start; address <= end; address += 0x20)
                            {
                                bool occupied = false;

                                for (const auto& other : v.sidConfigs)
                                {
                                    if (other.id != sid.id && other.baseAddress == address)
                                    {
                                        occupied = true;
                                        break;
                                    }
                                }

                                if (occupied)
                                    continue;

                                char label[8];

                                std::snprintf(label, sizeof(label), "$%04X", static_cast<unsigned int>(address));

                                const bool selected = (sid.baseAddress == address);

                                if (ImGui::Selectable(label, selected) && !selected)
                                {
                                    std::lock_guard<std::mutex> lock(outMutex_);

                                    UiCommand c;

                                    c.type = UiCommand::Type::SetSIDAddress;
                                    c.sidId = sid.id;
                                    c.sidBaseAddress = address;

                                    out_.push_back(std::move(c));
                                }

                                if (selected)
                                    ImGui::SetItemDefaultFocus();
                            }
                        };

                        drawAddressRange(0xD420, 0xD7E0);
                        drawAddressRange(0xDE00, 0xDEE0);
                        drawAddressRange(0xDF00, 0xDFE0);

                        ImGui::EndCombo();
                    }

                    ImGui::EndDisabled();

                    if (sid.id == 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        ImGui::SetTooltip("The primary SID is permanently mapped to $D400.");

                    int model = sid.sid8580 ? 1 : 0;

                    const char* models[] =
                    {
                        "MOS6581",
                        "MOS8580"
                    };

                    ImGui::SetNextItemWidth(150.0f);

                    if (ImGui::Combo("Model", &model, models, 2))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::SetSIDModel;
                        c.sidId = sid.id;
                        c.sid8580 = (model == 1);

                        out_.push_back(std::move(c));
                    }

                    bool enabled = sid.enabled;

                    ImGui::BeginDisabled(sid.id == 0);

                    if (ImGui::Checkbox("Enabled", &enabled))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::SetSIDEnabled;
                        c.sidId = sid.id;
                        c.sidEnabled = enabled;

                        out_.push_back(std::move(c));
                    }

                    ImGui::EndDisabled();

                    if (sid.id == 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        ImGui::SetTooltip("The primary SID cannot be disabled.");

                    int volume = static_cast<int>(sid.volume);

                    ImGui::SetNextItemWidth(150.0f);

                    if (ImGui::SliderInt("Volume", &volume, 0, 100, "%d%%"))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::SetSIDVolume;
                        c.sidId = sid.id;
                        c.sidVolume = static_cast<uint8_t>(volume);

                        out_.push_back(std::move(c));
                    }

                    int panning = static_cast<int>(sid.panning);

                    ImGui::SetNextItemWidth(150.0f);

                    if (ImGui::SliderInt("Panning", &panning, -100, 100, "%d"))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::SetSIDPanning;
                        c.sidId = sid.id;
                        c.sidPanning = static_cast<int8_t>(panning);

                        out_.push_back(std::move(c));
                    }

                    if (ImGui::IsItemHovered())
                    {
                        ImGui::SetTooltip("Left: -100 | Center: 0 | Right: 100");
                    }

                    ImGui::Text("Muted: %s", sid.muted ? "Yes" : "No");

                    bool muted = sid.muted;

                    if (ImGui::Checkbox("Muted", &muted))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::SetSIDMuted;
                        c.sidId = sid.id;
                        c.sidMuted = muted;

                        out_.push_back(std::move(c));
                    }

                    ImGui::BeginDisabled(sid.id == 0);

                    if (ImGui::Button("Remove SID"))
                    {
                        std::lock_guard<std::mutex> lock(outMutex_);

                        UiCommand c;

                        c.type = UiCommand::Type::RemoveSID;
                        c.sidId = sid.id;

                        out_.push_back(std::move(c));
                    }

                    ImGui::EndDisabled();

                    if (sid.id == 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        ImGui::SetTooltip("The primary SID cannot be removed.");

                    ImGui::Separator();

                    ImGui::PopID();
                }

                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("System"))
        {
            if (ImGui::MenuItem("Save Emulator State to File...", "Ctrl+S"))
                startSaveFileDialog("Save Emulator State (.sav)", { ".sav" }, UiCommand::Type::SaveState, true);
            if (ImGui::MenuItem("Load Emulator State from file...", "Ctrl+L"))
                startFileDialog("Select SAV image to load", { ".sav" }, UiCommand::Type::LoadState);

            ImGui::Separator();

            if (ImGui::MenuItem("ROM Manager..."))
                openROMManager();

            ImGui::Separator();

            if (ImGui::MenuItem("Warm Reset", "Ctrl+W"))
                push(UiCommand::Type::WarmReset);

            if (ImGui::MenuItem("Cold Reset", "Ctrl+Shift+R"))
                push(UiCommand::Type::ColdReset);

            ImGui::Separator();

            bool isPAL = v.pal;
            if (ImGui::MenuItem("NTSC", nullptr, !isPAL)) push(UiCommand::Type::SetNTSC);
            if (ImGui::MenuItem("PAL",  nullptr,  isPAL)) push(UiCommand::Type::SetPAL);

            ImGui::EndMenu();
        }

        if (v.ide64Available || !v.cartSwitches.empty() || !v.cartButtons.empty())
        {
            if (ImGui::BeginMenu("Cartridge"))
            {
                // IDE 64 If attaached
                drawIDE64Menu(v);

                // Cartridge switches (dynamic)
                if (!v.cartSwitches.empty())
                {
                    ImGui::Separator();

                    for (uint32_t si = 0; si < static_cast<uint32_t>(v.cartSwitches.size()); si++)
                    {
                        const auto& sw = v.cartSwitches[si];

                        if (ImGui::BeginMenu(sw.name.c_str()))
                        {
                            for (uint32_t p = 0; p < static_cast<uint32_t>(sw.positions.size()); p++)
                            {
                                bool selected = (sw.currentPos == p);
                                if (ImGui::MenuItem(sw.positions[p].c_str(), nullptr, selected))
                                {
                                    pushSetCartSwitch(si, p);
                                }
                            }
                            ImGui::EndMenu();
                        }
                    }
                }

                if (!v.cartButtons.empty())
                {
                    ImGui::Separator();

                    for (uint32_t bi = 0; bi < static_cast<uint32_t>(v.cartButtons.size()); ++bi)
                    {
                        const auto& bu = v.cartButtons[bi];

                        if (!bu.enabled)
                            ImGui::BeginDisabled();

                        if (ImGui::MenuItem(bu.name.c_str()))
                            pushCartButton(static_cast<uint32_t>(bu.index));

                        if (!bu.enabled)
                            ImGui::EndDisabled();
                    }
                }

                ImGui::EndMenu();
            }
        }

        if (ImGui::BeginMenu("Debug"))
        {
            if (ImGui::MenuItem("Machine Language Monitor", "F12"))
                push(UiCommand::Type::EnterMonitor);

            ImGui::MenuItem("Graphical Debugger", nullptr, &showDebugger_);

            ImGui::Separator();

            const bool paused = v.paused;

            if (ImGui::MenuItem(paused ? "Resume" : "Pause", "Ctrl+Space"))
                push(UiCommand::Type::TogglePause);

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help"))
        {
            if (ImGui::MenuItem("Help Center"))
                helpCenter.open();

            if (ImGui::MenuItem("Keyboard Shortcuts"))
                keyboardShortcutsRequested = true;

            ImGui::Separator();

            if (ImGui::MenuItem("Open Log Directory", nullptr, false, !logDirectory_.empty()))
                openLogDirectory();

            ImGui::Separator();

            if (ImGui::MenuItem("About"))
                aboutRequested = true;

            ImGui::EndMenu();
        }
                ImGui::EndMainMenuBar();
    }

    helpCenter.draw();

    drawROMManager();

    if (keyboardShortcutsRequested)
    {
        keyboardShortcutsOpen = true;
        ImGui::OpenPopup("Keyboard Shortcuts");
        keyboardShortcutsRequested = false;
    }

    if (ImGui::BeginPopupModal("Keyboard Shortcuts", &keyboardShortcutsOpen, ImGuiWindowFlags_AlwaysAutoResize))
    {
        drawKeyboardShortcutsTable();

        ImGui::Spacing();

        if (ImGui::Button("Close"))
        {
            keyboardShortcutsOpen = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    if (aboutRequested) { ImGui::OpenPopup("About C64 Emulator"); aboutRequested = false; }

    if (ImGui::BeginPopupModal("About C64 Emulator", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("C64 Emulator - ImGui Menu Overlay");
        ImGui::Separator();
        ImGui::Text("Name: %s\nVersion: %s\nBuild Date: %s", VersionInfo::NAME, VersionInfo::VERSION, VersionInfo::BUILD_DATE);
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    drawFileDialog();
}

bool EmulatorUI::isAllowedByExtension(const std::filesystem::path& path) const
{
    if (fileDlg.allowedExtensions.empty())
        return true;

    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    for (const auto& aRaw : fileDlg.allowedExtensions)
    {
        std::string a = aRaw;
        std::transform(a.begin(), a.end(), a.begin(), ::tolower);
        if (ext == a)
            return true;
    }
    return false;
}

void EmulatorUI::emitChosenPath(const std::filesystem::path& path)
{
    if (fileDlg.mode == FileDialog::Mode::SelectDirectory)
    {
        prepareROMBulkImport(path);

        fileDlg.open = false;
        fileDlg.selectedEntry.clear();
        fileDlg.fileName.clear();
        fileDlg.error.clear();

        return;
    }

    if (pendingType_ == UiCommand::Type::AttachDisk || pendingType_ == UiCommand::Type::CreateBlankDisk)
    {
        UiCommand cmd;

        cmd.type       = pendingType_;
        cmd.path       = path.string();
        cmd.deviceNum  = pendingDevice_;
        cmd.driveType  = pendingDriveType_;
        cmd.mechanism  = pendingMechanism_;

        out_.push_back(std::move(cmd));
    }
    else if (pendingType_ == UiCommand::Type::LoadIDE64Image)
    {
        pushLoadIDE64Image(pendingIDE64DeviceIndex_, path.string(), pendingIDE64ReadOnly_);
    }
    else if (pendingType_ == UiCommand::Type::CreateIDE64Image)
    {
        pushCreateIDE64Image(pendingIDE64DeviceIndex_, path.string(), pendingIDE64Sectors_);
    }
    else if (pendingType_ == UiCommand::Type::ImportROM)
    {
        std::lock_guard<std::mutex> lock(outMutex_);

        UiCommand cmd;

        cmd.type = UiCommand::Type::ImportROM;
        cmd.path = path.string();
        cmd.romType = pendingROMType_;
        cmd.romDirectory = romDirectory_.string();
        cmd.replaceROM = pendingROMReplace_;

        out_.push_back(std::move(cmd));
    }
    else if (pendingType_ == UiCommand::Type::PrinterExportPNG)
    {
        std::lock_guard<std::mutex> lock(outMutex_);

        UiCommand cmd;

        cmd.type = pendingType_;
        cmd.path = path.string();

        cmd.printerPageIndex = pendingPrinterPageIndex_;

        out_.push_back(std::move(cmd));
    }
    else
    {
        push(pendingType_, path.string());
    }

    fileDlg.open = false;
    fileDlg.selectedEntry.clear();
    fileDlg.fileName.clear();
    fileDlg.error.clear();
}

void EmulatorUI::drawIDE64Menu(const MediaViewState& v)
{
    if (!v.ide64Available)
        return;

    if (ImGui::BeginMenu("IDE64"))
    {
        for (const auto& dev : v.ide64Devices)
        {
            if (ImGui::BeginMenu(dev.name.c_str()))
            {
                if (ImGui::MenuItem("Load Image..."))
                    startIDE64LoadImageDialog(dev.index, false);

                if (ImGui::MenuItem("Load Image Read-only..."))
                    startIDE64LoadImageDialog(dev.index, true);

                if (ImGui::MenuItem("Create Blank Image..."))
                    startIDE64CreateImageDialog(dev.index);

                ImGui::Separator();

                if (ImGui::MenuItem("Save Image", nullptr, false, dev.present && dev.dirty && !dev.readOnly))
                    pushSaveIDE64Image(dev.index);

                if (ImGui::MenuItem("Eject Image", nullptr, false, dev.present))
                    pushEjectIDE64Image(dev.index);

                ImGui::EndMenu();
            }
        }

        ImGui::EndMenu();
    }
}

void EmulatorUI::drawDriveStatus(const MediaViewState& v)
{
    int presentCount = 0;

    for (const auto& drive : v.drives)
    {
        if (drive.present)
            ++presentCount;
    }

    if (presentCount == 0)
        return;

    ImGuiViewport* vp = ImGui::GetMainViewport();

    // One row for 1-2 drives, two rows for 3-4 drives.
    const bool twoRows = presentCount > 2;

    const float statusHeight = twoRows ? 58.0f : 34.0f;

    const ImVec2 pos(vp->WorkPos.x, vp->WorkPos.y + vp->WorkSize.y - statusHeight);

    const ImVec2 size(vp->WorkSize.x, statusHeight);

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);

    ImGui::SetNextWindowSize(size, ImGuiCond_Always);

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 4.0f));

    if (ImGui::Begin("##DriveStatusBar", nullptr, flags))
    {
        // One drive uses the whole width.
        // Two or more drives use two columns.
        const int columns = presentCount == 1 ? 1 : 2;

        ImGuiTableFlags tableFlags = ImGuiTableFlags_SizingStretchSame |ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoSavedSettings;

        if (ImGui::BeginTable("##DriveStatusTable", columns, tableFlags))
        {
            for (const auto& drive : v.drives)
            {
                if (!drive.present)
                    continue;

                ImGui::TableNextColumn();

                //
                // Drive name
                //
                if (!drive.modelName.empty())
                    ImGui::Text("D%d %s", drive.deviceNum, drive.modelName.c_str());
                else
                    ImGui::Text("D%d", drive.deviceNum);

                ImGui::SameLine(0.0f, 6.0f);

                //
                // Drive lights
                //
                if (!drive.lights.empty())
                    drawDriveLights(drive);

                ImGui::SameLine(0.0f, 6.0f);

                //
                // Track / sector
                //
                if (drive.mechanisms.size() > 1)
                {
                    // Multi-mechanism drives, such as the 4040.
                    bool first = true;

                    for (const auto& mech : drive.mechanisms)
                    {
                        if (!first)
                            ImGui::SameLine(0.0f, 10.0f);

                        first = false;

                        if (!mech.diskInserted)
                        {
                            ImGui::Text(
                                "%u: No Disk",
                                static_cast<unsigned>(mech.mechanismId)
                            );
                        }
                        else if (mech.track >= 0 && mech.sector >= 0)
                        {
                            ImGui::Text(
                                "%u: T/S %d/%d",
                                static_cast<unsigned>(mech.mechanismId),
                                mech.track,
                                mech.sector
                            );
                        }
                        else
                        {
                            ImGui::Text(
                                "%u: T/S --/--",
                                static_cast<unsigned>(mech.mechanismId)
                            );
                        }
                    }
                }
                else
                {
                    // Single-mechanism drives retain their existing display.
                    if (drive.diskInserted)
                    {
                        if (drive.hasTrackSector)
                        {
                            ImGui::Text(
                                "T/S %d/%d",
                                drive.track,
                                drive.sector
                            );
                        }
                        else
                        {
                            ImGui::TextUnformatted("T/S --/--");
                        }
                    }
                    else
                    {
                        ImGui::TextUnformatted("No Disk");
                    }
                }
            }

            ImGui::EndTable();
        }
    }

    ImGui::End();

    ImGui::PopStyleVar(3);
}

void EmulatorUI::drawDriveLights(const DriveStatusView& drive)
{
    for (size_t i = 0; i < drive.lights.size(); ++i)
    {
        const auto& light = drive.lights[i];

        ImGui::TextUnformatted(light.name.c_str());
        ImGui::SameLine();

        ImVec2 p = ImGui::GetCursorScreenPos();
        const float radius = 5.0f;
        ImVec2 center(p.x + radius, p.y + radius + 2.0f);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(center, radius, toImGuiColor(light.color, light.on));
        dl->AddCircle(center, radius, IM_COL32(0, 0, 0, 255), 0, 1.0f);

        ImGui::Dummy(ImVec2(radius * 2.0f + 4.0f, radius * 2.0f + 4.0f));

        if (i + 1 < drive.lights.size())
            ImGui::SameLine();
    }
}

void EmulatorUI::drawMouseMenu(const MediaViewState& v)
{
    if (ImGui::BeginMenu("Mouse (1351)"))
    {
        // Physical control port attachment
        if (ImGui::MenuItem("Port 1 Attached", "Alt+M+1", v.mouse1Attached))
            push(UiCommand::Type::ToggleMouse1);

        if (ImGui::MenuItem("Port 2 Attached", "Alt+M+2", v.mouse2Attached))
            push(UiCommand::Type::ToggleMouse2);

        ImGui::Separator();

        // Host mouse routing
        if (ImGui::BeginMenu("Active Mouse Port", v.mouse1Attached || v.mouse2Attached))
        {
            if (ImGui::MenuItem("Disabled", nullptr, v.activeMousePort == 0))
                pushSetActiveMousePort(0);

            if (ImGui::MenuItem("Port 1", nullptr, v.activeMousePort == 1, v.mouse1Attached))
                pushSetActiveMousePort(1);

            if (ImGui::MenuItem("Port 2", nullptr, v.activeMousePort == 2, v.mouse2Attached))
                pushSetActiveMousePort(2);

            ImGui::EndMenu();
        }

        // Mouse sensitivity
        if (ImGui::BeginMenu("Sensitivity"))
        {
            static constexpr float sensitivityValues[] =
            {
                0.25f,
                0.50f,
                0.75f,
                1.00f,
                1.25f,
                1.50f,
                2.00f,
                3.00f,
                5.00f
            };

            for (float sensitivity : sensitivityValues)
            {
                char label[32];

                std::snprintf(label, sizeof(label), "%.2fx", sensitivity);

                const bool selected = std::abs(v.mouseSensitivity - sensitivity) < 0.001f;

                if (ImGui::MenuItem(label, nullptr, selected))
                    pushSetMouseSensitivity(sensitivity);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Reset to Default"))
                pushSetMouseSensitivity(1.0f);

            ImGui::EndMenu();
        }

        ImGui::Separator();

        // Display current host mouse routing
        if (v.activeMousePort != 0)
            ImGui::TextDisabled("Active Port: %d", v.activeMousePort);
        else
            ImGui::TextDisabled("Host Mouse Disabled");

        ImGui::TextDisabled("Sensitivity: %.2fx", v.mouseSensitivity);

        ImGui::Separator();

        ImGui::TextDisabled("Ctrl+M: Capture / Release");

        ImGui::EndMenu();
    }
}

void EmulatorUI::drawPrinterMenu(const MediaViewState& v)
{
    if (!ImGui::BeginMenu("Printer"))
        return;

    const auto& printer = v.printer;

    if (!printer.attached)
    {
        if (ImGui::BeginMenu("Attach MPS-803"))
        {
            if (ImGui::MenuItem("Device 4"))
                push(UiCommand::Type::AttachMPS803, {}, 4);

            if (ImGui::MenuItem("Device 5"))
                push(UiCommand::Type::AttachMPS803, {}, 5);

            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::TextDisabled("No printer attached");
    }
    else
    {
        // Printer identification.
        ImGui::Text("%s - Device %d", printer.modelName.c_str(),  printer.deviceNum);
        ImGui::TextDisabled("ROM: %s", printer.romLoaded ? "Loaded" : "Not loaded");
        ImGui::Text("Bytes received: %zu", printer.bytesReceived);

        ImGui::Separator();

        if (ImGui::MenuItem("Print Preview", nullptr, printerPreviewOpen))
            printerPreviewOpen = !printerPreviewOpen;

        ImGui::Separator();

        // Online / offline toggle.
        if (ImGui::MenuItem("Online", nullptr, printer.online))
            pushSetPrinterOnline(!printer.online);

        if (ImGui::MenuItem("Reset Printer"))
            push(UiCommand::Type::ResetPrinter);

        ImGui::Separator();

        if (ImGui::MenuItem("Detach Printer (discards paper)"))
            push(UiCommand::Type::DetachPrinter);
    }

    ImGui::EndMenu();
}

void EmulatorUI::pushSetPrinterOnline(bool online)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand c;

    c.type = UiCommand::Type::SetPrinterOnline;
    c.printerOnline = online;

    out_.push_back(std::move(c));
}

void EmulatorUI::drawPrinterPreview(const MediaViewState& v, SDL_Renderer* renderer)
{
    const auto& printer = v.printer;

    if (!printer.attached)
    {
        printerPreviewOpen = false;
        printerPreviewPage = 0;

        printerFollowCurrentPage = true;

        printerClearAction = PrinterClearAction::None;

        releasePrinterPreviewTexture();
        return;
    }

    if (!printerPreviewOpen)
    {
        releasePrinterPreviewTexture();
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(650.0f, 750.0f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("MPS-803 Print Preview", &printerPreviewOpen))
    {
        if (printer.pages && !printer.pages->empty())
        {
            const std::size_t pageCount = printer.pages->size();

            // Follow the current printing page.
            if (printerFollowCurrentPage)
                printerPreviewPage = pageCount - 1;

            // Validate selected page.
            if (printerPreviewPage >= pageCount)
                printerPreviewPage = pageCount - 1;

            // Previous page.
            ImGui::BeginDisabled(printerPreviewPage == 0);

            if (ImGui::Button("Previous"))
            {
                --printerPreviewPage;
                printerFollowCurrentPage = false;
            }

            ImGui::EndDisabled();

            ImGui::SameLine();

            ImGui::Text("Page %zu of %zu", printerPreviewPage + 1, pageCount);

            ImGui::SameLine();

            // Next page.
            ImGui::BeginDisabled(printerPreviewPage + 1 >= pageCount);

            if (ImGui::Button("Next"))
            {
                ++printerPreviewPage;
                printerFollowCurrentPage = printerPreviewPage == pageCount - 1;
            }

            ImGui::EndDisabled();

            // Automatically follow printed output.
            ImGui::Checkbox("Follow Printing Page", &printerFollowCurrentPage);

            // Zoom controls.
            ImGui::SetNextItemWidth(180.0f);

            ImGui::SliderFloat("Zoom", &printerPreviewZoom, 0.5f, 3.0f, "%.2fx");

            ImGui::SameLine();

            if (ImGui::Button("Reset Zoom"))
                printerPreviewZoom = 1.0f;

            ImGui::Separator();

            drawPrinterPaperControls();

            ImGui::Separator();

            drawPrinterExportControls();

            ImGui::Separator();

            if (updatePrinterPreviewTexture(renderer, printer))
            {
                const float displayWidth = printerTextureWidth * printerPreviewZoom;
                const float displayHeight = printerTextureHeight * printerPreviewZoom;

                ImGui::BeginChild("PrinterPaper", ImVec2(0.0f, -30.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);

                ImGui::Image((ImTextureID)(intptr_t) printerPreviewTexture, ImVec2(displayWidth, displayHeight));

                ImGui::EndChild();

                ImGui::Text("%d x %d dots | %zu bytes received", printerTextureWidth, printerTextureHeight, printer.bytesReceived);
            }
            else
                ImGui::TextWrapped("Unable to render printer preview.");
        }
        else
            ImGui::TextDisabled("No virtual paper available.");
    }

    ImGui::End();
}

bool EmulatorUI::updatePrinterPreviewTexture(SDL_Renderer* renderer, const PrinterStatusView& printer)
{
    if (!renderer || !printer.pages || printer.pages->empty())
        return false;

    if (printerPreviewPage >= printer.pages->size())
        printerPreviewPage = printer.pages->size() - 1;

    const auto& page = printer.pages->at(printerPreviewPage);

    if (page.width <= 0 || page.height <= 0)
        return false;

    // Reuse the existing texture if nothing changed.
    if (printerPreviewTexture && printerTextureSnapshot == printer.pages && printerTexturePage == printerPreviewPage)
        return true;

    // Validate the paper data before modifying SDL resources.
    const std::size_t pixelCount = static_cast<std::size_t>(page.width) * static_cast<std::size_t>(page.height);

    if (page.pixels.size() != pixelCount)
        return false;

    // Convert grayscale paper data to RGBA pixels.
    std::vector<uint8_t> pixels(pixelCount * 4);

    for (std::size_t i = 0; i < pixelCount; ++i)
    {
        const uint8_t value = page.pixels[i];

        pixels[i * 4]     = value;
        pixels[i * 4 + 1] = value;
        pixels[i * 4 + 2] = value;
        pixels[i * 4 + 3] = 255;
    }

    // Recreate the texture if its dimensions changed.
    if (!printerPreviewTexture || printerTextureWidth != page.width || printerTextureHeight != page.height)
    {
        SDL_Texture* newTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
            page.width, page.height);

        if (!newTexture)
            return false;

        SDL_SetTextureScaleMode(newTexture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(newTexture, SDL_BLENDMODE_NONE);

        // Upload before replacing the existing texture.
        if (!SDL_UpdateTexture(newTexture, nullptr, pixels.data(), page.width * 4))
        {
            SDL_DestroyTexture(newTexture);
            return false;
        }

        // The replacement is ready.
        releasePrinterPreviewTexture();

        printerPreviewTexture = newTexture;
        printerTextureWidth = page.width;
        printerTextureHeight = page.height;
    }
    else
    {
        // Update the existing texture.
        if (!SDL_UpdateTexture(printerPreviewTexture, nullptr, pixels.data(), page.width * 4))
        {
            printerTextureSnapshot.reset();
            return false;
        }
    }

    printerTextureSnapshot = printer.pages;
    printerTexturePage = printerPreviewPage;

    return true;
}

void EmulatorUI::drawPrinterPaperControls()
{
    if (ImGui::Button("Line Feed"))
    {
        push(UiCommand::Type::PrinterLineFeed);
        printerFollowCurrentPage = true;
    }

    ImGui::SameLine();

    if (ImGui::Button("Form Feed"))
    {
        push(UiCommand::Type::PrinterFormFeed);
        printerFollowCurrentPage = true;
    }

    if (ImGui::Button("Clear Printing Page"))
    {
        printerClearAction = PrinterClearAction::CurrentPage;
        ImGui::OpenPopup("Clear Printer Paper");
    }

    ImGui::SameLine();

    if (ImGui::Button("Clear All Pages"))
    {
        printerClearAction = PrinterClearAction::AllPages;
        ImGui::OpenPopup("Clear Printer Paper");
    }

    if (ImGui::BeginPopupModal("Clear Printer Paper", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (printerClearAction == PrinterClearAction::CurrentPage)
            ImGui::TextWrapped("Clear the current printing page?");
        else
            ImGui::TextWrapped("Clear all printed pages?");

        ImGui::TextDisabled("This action cannot be undone.");

        ImGui::Separator();

        if (ImGui::Button("Clear", ImVec2(120.0f, 0.0f)))
        {
            if (printerClearAction == PrinterClearAction::CurrentPage)
            {
                push(UiCommand::Type::PrinterClearCurrentPage);
                printerFollowCurrentPage = true;
            }
            else if (printerClearAction == PrinterClearAction::AllPages)
            {
                push(UiCommand::Type::PrinterClearAllPages);
                printerPreviewPage = 0;
                printerFollowCurrentPage = true;
            }

            printerClearAction = PrinterClearAction::None;
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)))
        {
            printerClearAction = PrinterClearAction::None;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void EmulatorUI::drawPrinterExportControls()
{
    if (ImGui::Button("Export Page as PNG"))
    {
        pendingPrinterPageIndex_ = printerPreviewPage;

        startSaveFileDialog("Export Printer Page", { ".png" }, UiCommand::Type::PrinterExportPNG,
            false);
    }

    ImGui::SameLine();

    if (ImGui::Button("Export All as PDF"))
        startSaveFileDialog("Export Printer Document", { ".pdf" }, UiCommand::Type::PrinterExportPDF, false);
}

ImU32 EmulatorUI::toImGuiColor(EmulatorUI::DriveLightColor color, bool on)
{
    if (!on)
        return IM_COL32(40, 40, 40, 255);

    switch (color)
    {
        case EmulatorUI::DriveLightColor::Green:    return IM_COL32(0, 220, 80, 255);
        case EmulatorUI::DriveLightColor::Red:      return IM_COL32(255, 60, 60, 255);
        case EmulatorUI::DriveLightColor::Yellow:   return IM_COL32(255, 220, 60, 255);

        case EmulatorUI::DriveLightColor::Amber:    return IM_COL32(255, 180, 60, 255);
        default:                                    return IM_COL32(200, 200, 200, 255);
    }
}

EmulatorUI::DriveLightColor EmulatorUI::toUiColor(IDriveIndicatorView::DriveIndicatorColor c)
{
    switch (c)
    {
        case IDriveIndicatorView::DriveIndicatorColor::Green:  return EmulatorUI::DriveLightColor::Green;
        case IDriveIndicatorView::DriveIndicatorColor::Red:    return EmulatorUI::DriveLightColor::Red;
        case IDriveIndicatorView::DriveIndicatorColor::Yellow: return EmulatorUI::DriveLightColor::Yellow;
        case IDriveIndicatorView::DriveIndicatorColor::Amber:  return EmulatorUI::DriveLightColor::Amber;
        default:                                               return EmulatorUI::DriveLightColor::Green;
    }
}


void EmulatorUI::drawDriveDiskMenu(const MediaViewState& v, int dev)
{
    char driveLabel[32];
    std::snprintf(driveLabel, sizeof(driveLabel), "Drive %d", dev);

    if (!ImGui::BeginMenu(driveLabel))
        return;

    const bool ieee488Active = v.ieee488MapperActive;
    const UiCommand::DriveType existingType = getDriveTypeForDev(v, dev);
    const bool drivePresent = existingType != UiCommand::DriveType::None;
    const bool canUse1541 = !drivePresent || existingType == UiCommand::DriveType::D1541;
    const bool canUse1571 = !drivePresent || existingType == UiCommand::DriveType::D1571;
    const bool canUse1581 = !drivePresent || existingType == UiCommand::DriveType::D1581;
    const bool canUse2031 = !drivePresent || existingType == UiCommand::DriveType::D2031;
    const bool canUse4040 = !drivePresent || existingType == UiCommand::DriveType::D4040;

    //
    // Insert Disk Image
    //
    if (ImGui::BeginMenu("Insert Disk Image..."))
    {
        if (ieee488Active)
        {
            //
            // Commodore 2031
            //
            if (ImGui::MenuItem("2031 (D64/G64/NIB)", nullptr, false, canUse2031))
                startDiskFileDialog(dev, UiCommand::DriveType::D2031, 0);

            //
            // Commodore 4040 - Mechanism-aware insertion
            //
            if (ImGui::BeginMenu("4040 (D64)", canUse4040))
            {
                const DriveStatusView* driveStatus = nullptr;

                // Find the currently attached drive.
                for (const auto& ds : v.drives)
                {
                    if (ds.deviceNum == dev && ds.present)
                    {
                        driveStatus = &ds;
                        break;
                    }
                }

                if (driveStatus && driveStatus->driveType == UiCommand::DriveType::D4040 && !driveStatus->mechanisms.empty())
                {
                    // Existing drive: use its reported mechanisms.
                    for (const auto& mechanism : driveStatus->mechanisms)
                    {
                        const std::string label = "Mechanism " + std::to_string(mechanism.mechanismId) + "...";

                        if (ImGui::MenuItem(label.c_str()))
                            startDiskFileDialog(dev, UiCommand::DriveType::D4040, mechanism.mechanismId);
                    }
                }
                else
                {
                    //
                    // No drive instance exists yet.
                    // Use the model's declared mechanism count.
                    //
                    const uint32_t mechanismCount = getDriveModelMechanismCount(UiCommand::DriveType::D4040);

                    for (uint32_t mechanism = 0;
                         mechanism < mechanismCount;
                         ++mechanism)
                    {
                        const std::string label = "Mechanism " + std::to_string(mechanism) + "...";

                        if (ImGui::MenuItem(label.c_str()))
                            startDiskFileDialog(dev, UiCommand::DriveType::D4040, mechanism);
                    }
                }

                ImGui::EndMenu();
            }
        }
        else
        {
            //
            // Standard IEC drives
            //
            if (ImGui::MenuItem("1541 (D64/G64/NIB)", nullptr, false, canUse1541))
                startDiskFileDialog(dev, UiCommand::DriveType::D1541, 0);

            if (ImGui::MenuItem("1571 (D64/G64/G71/NIB/D71)", nullptr, false, canUse1571))
                startDiskFileDialog(dev, UiCommand::DriveType::D1571, 0);

            if (ImGui::MenuItem("1581 (D81)", nullptr, false, canUse1581))
                startDiskFileDialog(dev, UiCommand::DriveType::D1581, 0);
        }

        ImGui::EndMenu();
    }

    //
    // Create Blank Disk
    //
    if (ImGui::BeginMenu("Create Blank Disk"))
    {
        if (ieee488Active)
        {
            // IEEE-488 format.

            if (ImGui::MenuItem("D64 (2031)", nullptr, false, canUse2031))
                startCreateBlankDiskDialog(dev, UiCommand::DriveType::D2031);

            if (ImGui::MenuItem("D64 (4040)", nullptr, false, canUse4040))
                startCreateBlankDiskDialog(dev, UiCommand::DriveType::D4040);
        }
        else
        {
            // IEC drive formats.

            if (ImGui::MenuItem("D64", nullptr, false, canUse1541))
                startCreateBlankDiskDialog(dev, UiCommand::DriveType::D1541);

            if (ImGui::MenuItem("D71", nullptr, false, canUse1571))
                startCreateBlankDiskDialog(dev, UiCommand::DriveType::D1571);

            if (ImGui::MenuItem("D81", nullptr, false, canUse1581))
                startCreateBlankDiskDialog(dev, UiCommand::DriveType::D1581);
        }

        ImGui::EndMenu();
    }

    //
    // Eject Disk
    //
    const DriveStatusView* driveStatus = nullptr;

    // Locate the attached drive.
    for (const auto& ds : v.drives)
    {
        if (ds.deviceNum == dev && ds.present)
        {
            driveStatus = &ds;
            break;
        }
    }

    if (driveStatus && driveStatus->mechanisms.size() > 1)
    {
        //
        // Multi-mechanism drive
        //
        bool anyDiskInserted = false;

        for (const auto& mechanism : driveStatus->mechanisms)
        {
            if (mechanism.diskInserted)
            {
                anyDiskInserted = true;
                break;
            }
        }

        if (ImGui::BeginMenu("Eject Disk", anyDiskInserted))
        {
            for (const auto& mechanism : driveStatus->mechanisms)
            {
                std::string label = "Mechanism " + std::to_string(mechanism.mechanismId);

                if (mechanism.diskInserted && !mechanism.imagePath.empty())
                {
                    const std::filesystem::path imagePath(mechanism.imagePath);

                    label += " - " + imagePath.filename().string();
                }
                else
                    label += " - Empty";

                if (ImGui::MenuItem(label.c_str(), nullptr, false, mechanism.diskInserted))
                    pushEjectDisk(dev, mechanism.mechanismId);
            }

            ImGui::EndMenu();
        }
    }
    else
    {
        //
        // Single-mechanism drive
        //
        const bool hasDisk = driveStatus && !driveStatus->mechanisms.empty() && driveStatus->mechanisms.front().diskInserted;

        if (ImGui::MenuItem("Eject Disk", nullptr, false, hasDisk))
            pushEjectDisk(dev, 0);
    }

    //
    // Drive Hardware Controls
    //
    ImGui::Separator();

    //
    // Reset Drive
    //
    if (ImGui::MenuItem("Reset Drive", nullptr, false, drivePresent))
        push(UiCommand::Type::ResetDrive, std::string{}, dev, existingType);

    //
    // Detach Drive
    //
    if (ImGui::MenuItem("Detach Drive", nullptr, false, drivePresent))
        push(UiCommand::Type::DetachDrive, std::string{}, dev, existingType);

    ImGui::EndMenu();
}

bool EmulatorUI::driveHasDisk(const MediaViewState& v, int dev)
{
    for (const auto& ds : v.drives)
    {
        if (ds.deviceNum == dev)
            return ds.present && ds.diskInserted;
    }

    return false;
}

void EmulatorUI::pushEjectDisk(int deviceNum, uint32_t mechanism)
{
    UiCommand cmd;

    cmd.type = UiCommand::Type::EjectDisk;
    cmd.deviceNum = deviceNum;
    cmd.mechanism = mechanism;

    out_.push_back(std::move(cmd));
}

UiCommand::DriveType EmulatorUI::getDriveTypeForDev(const MediaViewState& v, int dev) const
{
    for (const auto& ds : v.drives)
    {
        if (ds.deviceNum == dev && ds.present)
            return ds.driveType;
    }

    return UiCommand::DriveType::None;
}

void EmulatorUI::showMediaLoadError(const MediaError& error)
{
    std::cerr
        << "[EmulatorUI] "
        << mediaTypeName(error.type)
        << " could not be "
        << mediaOperationName(error.operation)
        << ".\n";

    if (!error.path.empty())
        std::cerr << "File: " << error.path << '\n';

    std::cerr << "Reason: " << error.reason << std::endl;

    mediaErrorQueue_.push_back(error);
}

void EmulatorUI::releasePrinterPreviewTexture()
{
    if (printerPreviewTexture)
    {
        SDL_DestroyTexture(printerPreviewTexture);
        printerPreviewTexture = nullptr;
    }

    printerTextureWidth = 0;
    printerTextureHeight = 0;
    printerTexturePage = 0;

    printerTextureSnapshot.reset();
}

void EmulatorUI::setLogDirectory(const std::filesystem::path& path)
{
    logDirectory_ = path;
}

void EmulatorUI::openLogDirectory()
{
    try
    {
        if (logDirectory_.empty())
        {
            showMediaLoadError({MediaType::System, "", "The log directory has not been configured.", MediaOperation::Open});
            return;
        }

        std::filesystem::create_directories(logDirectory_);

        const auto path = std::filesystem::absolute(logDirectory_).generic_u8string();

        std::string url = "file://";

        if (path.front() != '/')
            url += '/';

        // Encode characters that are not valid in a URI.
        const char* hex = "0123456789ABCDEF";

        for (unsigned char ch : path)
        {
            if ((ch >= 'A' && ch <= 'Z') ||
                (ch >= 'a' && ch <= 'z') ||
                (ch >= '0' && ch <= '9') ||
                ch == '/' || ch == ':' ||
                ch == '-' || ch == '_' ||
                ch == '.' || ch == '~')
            {
                url += static_cast<char>(ch);
            }
            else
            {
                url += '%';
                url += hex[ch >> 4];
                url += hex[ch & 0x0F];
            }
        }

        if (!SDL_OpenURL(url.c_str()))
        {
            showMediaLoadError({MediaType::System, logDirectory_.string(), std::string("Unable to open log directory:\n\n") + SDL_GetError(),
                MediaOperation::Open});
        }
    }
    catch (const std::exception& e)
    {
        showMediaLoadError({MediaType::System, logDirectory_.string(), e.what(), MediaOperation::Open});
    }
}

const char* EmulatorUI::mediaTypeName(MediaType type)
{
    switch(type)
    {
        case MediaType::Tape:       return "Cassette";
        case MediaType::Disk:       return "Disk";
        case MediaType::Cartridge:  return "Cartridge";
        case MediaType::Program:    return "Program";
        case MediaType::IDE64:      return "IDE64";
        case MediaType::Printer:    return "Printer";
        case MediaType::Drive:      return "Drive";
        case MediaType::SaveState:  return "Save State";
        case MediaType::SID:        return "SID";
        case MediaType::REU:        return "REU";
        case MediaType::Modem:      return "Modem";
        case MediaType::SwiftLink:  return "SwiftLink";
        case MediaType::Turbo232:   return "Turbo232";
        case MediaType::Input:      return "Input";
        case MediaType::System:     return "System";
        case MediaType::Debugger:   return "Debugger";
    }

    return "Media";
}

const char* EmulatorUI::mediaOperationName(MediaOperation operation)
{
    switch (operation)
    {
        case MediaOperation::Load:      return "loaded";
        case MediaOperation::Create:    return "created";
        case MediaOperation::Save:      return "saved";
        case MediaOperation::Eject:     return "ejected";
        case MediaOperation::Attach:    return "attached";
        case MediaOperation::Detach:    return "detached";
        case MediaOperation::Reset:     return "reset";
        case MediaOperation::Configure: return "configured";
        case MediaOperation::Enable:    return "enabled";
        case MediaOperation::Disable:   return "disabled";
        case MediaOperation::Open:      return "opened";
        case MediaOperation::Execute:   return "executed";
        case MediaOperation::Shutdown:  return "shut down";
    }

    return "processed";
}

void EmulatorUI::setROMDirectory(const std::filesystem::path& path)
{
    romDirectory_ = path;
    romStatusDirty_ = true;
}

void EmulatorUI::setROMPath(ROMType type, const std::string& path)
{
    romPaths_[type] = path;
    romStatusDirty_ = true;
}

void EmulatorUI::refreshROMStatus()
{
    availableROMPaths_.clear();
    removableROMs_.clear();
    romChecksums_.clear();

    for (const auto& definition : ROMManager::getROMDefinitions())
    {
        std::string configuredPath;

        const auto it = romPaths_.find(definition.type);

        if (it != romPaths_.end())
            configuredPath = it->second;

        availableROMPaths_[definition.type] = ROMManager::findROM(definition.type, configuredPath, romDirectory_);
        removableROMs_[definition.type] = ROMManager::canRemoveROM(definition.type, romDirectory_);

        const auto& availablePath = availableROMPaths_[definition.type];

        if (!availablePath.empty())
            romChecksums_[definition.type] = SHA256::calculateFile(availablePath);
    }

    romStatusDirty_ = false;
}

void EmulatorUI::drawROMManager()
{
    if (!romManagerOpen_)
        return;

    if (romStatusDirty_)
        refreshROMStatus();

    ImGui::SetNextWindowSize(ImVec2(750.0f, 550.0f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("ROM Manager", &romManagerOpen_))
    {
        const auto& definitions = ROMManager::getROMDefinitions();

        size_t installed = 0;

        for (const auto& entry : availableROMPaths_)
        {
            if (!entry.second.empty())
                ++installed;
        }

        ImGui::TextUnformatted("System and peripheral firmware");

        ImGui::Spacing();

        ImGui::Text("Available ROMs: %zu / %zu", installed, definitions.size());

        ImGui::ProgressBar(definitions.empty() ? 0.0f : static_cast<float>(installed) / static_cast<float>(definitions.size()),
            ImVec2(-1.0f, 0.0f));

        ImGui::Spacing();

        ImGui::TextWrapped(
            "System ROMs are required to boot. "
            "Peripheral ROMs are optional.");

        ImGui::TextWrapped(
            "System ROM changes require an emulator restart. "
            "Peripheral ROM changes take effect when the "
            "peripheral is reattached.");

        ImGui::Separator();

        const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_ScrollY;

        if (ImGui::BeginTable("ROMTable", 5, tableFlags, ImVec2(0.0f, 300.0f)))
        {
            ImGui::TableSetupColumn("Device");
            ImGui::TableSetupColumn("ROM");
            ImGui::TableSetupColumn("Size");
            ImGui::TableSetupColumn("Status");
            ImGui::TableSetupColumn("Action");

            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            for (const auto& definition : definitions)
            {
                ImGui::PushID(static_cast<int>(definition.type));

                const auto it = availableROMPaths_.find(definition.type);
                const bool available = it != availableROMPaths_.end() && !it->second.empty();

                std::string sizeText;

                for (const auto size : definition.acceptedSizes)
                {
                    if (!sizeText.empty())
                        sizeText += " / ";

                    sizeText += std::to_string(size / 1024);
                    sizeText += " KB";
                }

                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(definition.category);

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(definition.name);

                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(sizeText.c_str());

                ImGui::TableSetColumnIndex(3);

                if (available)
                {
                    ImGui::TextColored(ImVec4(0.25f, 0.85f, 0.35f, 1.0f), "Available");

                    if (ImGui::IsItemHovered())
                    {
                        ImGui::BeginTooltip();

                        ImGui::TextUnformatted("ROM file:");

                        ImGui::TextUnformatted(it->second.c_str());

                        const auto checksum = romChecksums_.find(definition.type);

                        if (checksum != romChecksums_.end() && !checksum->second.empty())
                        {
                            ImGui::Separator();

                            const KnownROM* known = ROMManager::identifyROM(checksum->second);

                            if (known)
                            {
                                ImGui::TextColored(ImVec4(0.25f, 0.85f, 0.35f, 1.0f), "Recognized firmware");

                                ImGui::TextUnformatted(known->revision);

                                if (known->type != definition.type)
                                {
                                    ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "Incorrect ROM type!");
                                }
                            }
                            else
                                ImGui::TextDisabled("Unrecognized or custom firmware");

                            ImGui::Separator();

                            ImGui::TextUnformatted("SHA-256:");

                            ImGui::TextUnformatted(checksum->second.c_str());
                        }

                        ImGui::EndTooltip();
                    }
                }
                else
                    ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "Missing");

                ImGui::TableSetColumnIndex(4);

                ImGui::BeginDisabled(fileDlg.open || romDirectory_.empty());

                if (available)
                {
                    if (ImGui::Button("Replace..."))
                        startROMFileDialog(definition.type, true);
                }
                else
                {
                    if (ImGui::Button("Install..."))
                        startROMFileDialog(definition.type, false);
                }

                if (removableROMs_[definition.type])
                {
                    ImGui::SameLine();

                    if (ImGui::Button("Remove..."))
                    {
                        pendingROMRemoval_ = definition.type;
                        romRemovalRequested_ = true;
                    }
                }

                ImGui::EndDisabled();

                ImGui::PopID();
            }

            ImGui::EndTable();
        }

        ImGui::Spacing();

        ImGui::TextUnformatted("User ROM directory:");

        ImGui::TextWrapped("%s", romDirectory_.string().c_str());

        ImGui::Spacing();

        ImGui::BeginDisabled(fileDlg.open || romDirectory_.empty());

        if (ImGui::Button("Import ROM Folder..."))
            startROMDirectoryDialog();

        ImGui::EndDisabled();

        ImGui::SameLine();

        if (ImGui::Button("Refresh"))
            refreshROMStatus();

        ImGui::SameLine();

        if (ImGui::Button("Close"))
            romManagerOpen_ = false;
    }

    drawROMRemovalConfirmation();
    drawROMBulkImportConfirmation();

    ImGui::End();
}

void EmulatorUI::startROMFileDialog(ROMType type, bool replaceExisting)
{
    const auto& definition = ROMManager::getROMDefinition(type);

    pendingROMType_ = type;
    pendingROMReplace_ = replaceExisting;

    const std::string title = std::string(replaceExisting ? "Select Replacement " : "Select ") + definition.name + " ROM";

    startFileDialog(title.c_str(), {}, UiCommand::Type::ImportROM);
}

void EmulatorUI::openROMManager()
{
    romManagerOpen_ = true;
    romStatusDirty_ = true;
}

void EmulatorUI::drawROMRemovalConfirmation()
{
    if (romRemovalRequested_)
    {
        ImGui::OpenPopup("Remove ROM");
        romRemovalRequested_ = false;
    }

    if (ImGui::BeginPopupModal("Remove ROM", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        const auto& definition = ROMManager::getROMDefinition(pendingROMRemoval_);

        ImGui::Text("Remove the %s ROM?", definition.name);

        ImGui::Spacing();

        ImGui::TextWrapped(
            "This will delete the imported ROM from "
            "the user ROM directory.");

        ImGui::TextWrapped(
            "An already attached peripheral will continue "
            "using its loaded firmware until detached.");

        ImGui::TextWrapped(
            "The ROM may need to be installed again before "
            "the peripheral can be reattached.");

        ImGui::Separator();

        if (ImGui::Button("Remove", ImVec2(120.0f, 0.0f)))
        {
            pushRemoveROM(pendingROMRemoval_);

            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }
}

void EmulatorUI::pushRemoveROM(ROMType type)
{
    std::lock_guard<std::mutex> lock(outMutex_);

    UiCommand cmd;

    cmd.type = UiCommand::Type::RemoveROM;
    cmd.romType = type;
    cmd.romDirectory = romDirectory_.string();

    out_.push_back(std::move(cmd));
}

void EmulatorUI::startROMDirectoryDialog()
{
    startFileDialog("Select ROM Directory", {}, UiCommand::Type::ImportROM);
    fileDlg.mode = FileDialog::Mode::SelectDirectory;
}

void EmulatorUI::prepareROMBulkImport(const std::filesystem::path& directory)
{
    refreshROMStatus();

    romBulkCandidates_.clear();

    const auto candidates = ROMManager::scanROMDirectory(directory);

    for (const auto& candidate : candidates)
    {
        const auto it = availableROMPaths_.find(candidate.type);

        // Never replace an already available ROM during bulk import.
        if (it != availableROMPaths_.end() && !it->second.empty())
            continue;

        romBulkCandidates_.push_back(candidate);
    }

    romBulkImportRequested_ = true;
    romManagerOpen_ = true;
}

void EmulatorUI::drawROMBulkImportConfirmation()
{
    if (romBulkImportRequested_)
    {
        ImGui::OpenPopup("Import ROM Folder");
        romBulkImportRequested_ = false;
    }

    if (ImGui::BeginPopupModal("Import ROM Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("ROM candidates found: %zu", romBulkCandidates_.size());

        ImGui::Spacing();

        ImGui::TextWrapped("Files are matched by recognized filenames "
            "and accepted ROM sizes.");

        ImGui::TextWrapped("Existing ROMs, unknown files and ambiguous "
            "matches are skipped.");

        ImGui::Separator();

        if (romBulkCandidates_.empty())
            ImGui::TextDisabled("No new recognizable ROMs were found.");
        else
        {
            if (ImGui::BeginTable("ROMImportPreview", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg, ImVec2(500.0f, 0.0f)))
            {
                ImGui::TableSetupColumn("ROM");
                ImGui::TableSetupColumn("Source File");
                ImGui::TableHeadersRow();

                for (const auto& candidate : romBulkCandidates_)
                {
                    const auto& definition = ROMManager::getROMDefinition(candidate.type);

                    ImGui::TableNextRow();

                    ImGui::TableSetColumnIndex(0);

                    ImGui::TextUnformatted(definition.name);

                    ImGui::TableSetColumnIndex(1);

                    ImGui::TextUnformatted(candidate.source.filename().string().c_str());
                }

                ImGui::EndTable();
            }
        }

        ImGui::Spacing();

        ImGui::BeginDisabled(romBulkCandidates_.empty());

        if (ImGui::Button("Import All"))
        {
            std::lock_guard<std::mutex> lock(outMutex_);

            for (const auto& candidate : romBulkCandidates_)
            {
                UiCommand cmd;

                cmd.type = UiCommand::Type::ImportROM;
                cmd.romType = candidate.type;
                cmd.path = candidate.source.string();
                cmd.romDirectory = romDirectory_.string();
                cmd.replaceROM = false;

                out_.push_back(std::move(cmd));
            }

            romBulkCandidates_.clear();

            ImGui::CloseCurrentPopup();
        }

        ImGui::EndDisabled();

        ImGui::SameLine();

        if (ImGui::Button("Cancel"))
        {
            romBulkCandidates_.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}
