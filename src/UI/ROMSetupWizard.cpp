// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <stdexcept>
#include "Common/ApplicationIcon.h"
#include "UI/ROMSetupWizard.h"

ROMSetupWizard::ROMSetupWizard(const std::filesystem::path& userROMDirectory, const std::string& basicROM, const std::string& kernalROM,
    const std::string& characterROM) :
    userROMDirectory_(userROMDirectory),
    basicROM_(basicROM),
    kernalROM_(kernalROM),
    characterROM_(characterROM)
{

}

ROMSetupWizard::~ROMSetupWizard() = default;

bool ROMSetupWizard::run()
{
    completed_ = false;
    cancelled_ = false;
    currentPage_ = Page::Welcome;

    errorMessage_.clear();
    successMessage_.clear();

    refreshROMStatus();

    // Create the standalone setup window.
    SDL_Window* window = SDL_CreateWindow("Commodore 64 Emulator - First-Time Setup", 800, 520, SDL_WINDOW_RESIZABLE);

    if (!window)
        throw std::runtime_error(std::string("Unable to create ROM setup window: ") + SDL_GetError());

    ApplicationIcon::apply(window);

    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SetWindowMinimumSize(window, 640, 480);

    // Create the setup renderer.
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);

    if (!renderer)
    {
        const std::string error = SDL_GetError();

        SDL_DestroyWindow(window);

        throw std::runtime_error("Unable to create ROM setup renderer: " + error);
    }

    SDL_SetRenderVSync(renderer, 1);

    setupWindow_ = window;

    // Create an independent ImGui context.
    IMGUI_CHECKVERSION();

    ImGuiContext* previousContext = ImGui::GetCurrentContext();
    ImGuiContext* context = ImGui::CreateContext();

    ImGui::SetCurrentContext(context);

    // Do not persist temporary wizard window settings.
    ImGui::GetIO().IniFilename = nullptr;

    ImGui::StyleColorsLight();

    ImGuiStyle& style = ImGui::GetStyle();

    float dpiScale = SDL_GetWindowDisplayScale(window);

    if (dpiScale <= 0.0f)
        dpiScale = 1.0f;

    style.FontSizeBase = 16.0f;
    style.FontScaleDpi = dpiScale;

    style.WindowRounding = 0.0f;
    style.FrameRounding = 5.0f;
    style.ChildRounding = 5.0f;
    style.WindowPadding = ImVec2(20.0f, 20.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);

    style.ScaleAllSizes(dpiScale);

    bool platformInitialized = false;
    bool rendererInitialized = false;

    // Release resources in reverse initialization order.
    const auto cleanup = [&]()
    {
        if (rendererInitialized)
            ImGui_ImplSDLRenderer3_Shutdown();

        if (platformInitialized)
            ImGui_ImplSDL3_Shutdown();

        ImGui::DestroyContext(context);
        ImGui::SetCurrentContext(previousContext);

        SDL_DestroyRenderer(renderer);
        setupWindow_ = nullptr;
        fileDialogResult_.reset();
        SDL_DestroyWindow(window);
    };

    try
    {
        platformInitialized = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);

        if (!platformInitialized)
            throw std::runtime_error("Unable to initialize ROM setup SDL3 backend.");

        rendererInitialized = ImGui_ImplSDLRenderer3_Init(renderer);

        if (!rendererInitialized)
            throw std::runtime_error("Unable to initialize ROM setup renderer backend.");

        const SDL_WindowID windowID = SDL_GetWindowID(window);

        // Standalone wizard event and rendering loop.
        while (!completed_ && !cancelled_)
        {
            SDL_Event event;

            while (SDL_PollEvent(&event))
            {
                ImGui_ImplSDL3_ProcessEvent(&event);

                if (!fileDialogResult_)
                {
                    if (event.type == SDL_EVENT_QUIT)
                        cancelled_ = true;

                    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == windowID)
                        cancelled_ = true;
                }
            }

            if (cancelled_)
                break;

            // Process completed native file selections.
            processFileDialog();

            // Start a new ImGui frame.
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();

            // Fill the entire SDL window.
            const ImGuiViewport* viewport = ImGui::GetMainViewport();

            ImGui::SetNextWindowPos(viewport->Pos);
            ImGui::SetNextWindowSize(viewport->Size);

            const ImGuiWindowFlags flags =
                ImGuiWindowFlags_NoTitleBar |
                ImGuiWindowFlags_NoResize |
                ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBringToFrontOnFocus;

            ImGui::Begin("ROMSetupWizard", nullptr, flags);

            renderWizard();

            ImGui::End();

            // Render the setup window.
            ImGui::Render();

            SDL_SetRenderDrawColor(renderer, 240, 240, 240, 255);

            SDL_RenderClear(renderer);

            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);

            SDL_RenderPresent(renderer);

            SDL_Delay(1);
        }
    }
    catch (...)
    {
        cleanup();
        throw;
    }

    cleanup();

    return completed_ && !cancelled_;
}

const std::string& ROMSetupWizard::getBasicROM() const
{
    return basicROM_;
}

const std::string& ROMSetupWizard::getKernalROM() const
{
    return kernalROM_;
}

const std::string& ROMSetupWizard::getCharacterROM() const
{
    return characterROM_;
}

void ROMSetupWizard::setPeripheralROMPath(ROMType type, const std::string& path)
{
    const auto& definition = ROMManager::getROMDefinition(type);

    if (definition.required)
        return;

    peripheralROMs_[type].path = path;
    peripheralROMs_[type].ready = false;
}

std::string ROMSetupWizard::getPeripheralROMPath(ROMType type) const
{
    const auto it = peripheralROMs_.find(type);

    if (it == peripheralROMs_.end())
        return {};

    if (!it->second.ready)
        return {};

    return it->second.path;
}

bool ROMSetupWizard::requiredROMsReady() const
{
    return basicReady_ && kernalReady_ && characterReady_;
}

void ROMSetupWizard::renderWizard()
{
    const float scale = ImGui::GetFontSize() / 16.0f;
    const float sidebarWidth = 190.0f * scale;
    const float navigationHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f;

    // Left navigation sidebar.
    ImGui::BeginChild("WizardSidebar", ImVec2(sidebarWidth, -navigationHeight), ImGuiChildFlags_Borders);

    renderSidebar();

    ImGui::EndChild();

    ImGui::SameLine();

    // Main page content.
    ImGui::BeginChild("WizardContent", ImVec2(0.0f, -navigationHeight));

    switch (currentPage_)
    {
        case Page::Welcome:
            renderWelcomePage();
            break;

        case Page::SystemROMs:
            renderSystemROMsPage();
            break;

        case Page::PeripheralROMs:
            renderPeripheralROMsPage();
            break;

        case Page::Finish:
            renderFinishPage();
            break;
    }

    ImGui::EndChild();

    ImGui::Separator();

    renderNavigation();
}

void ROMSetupWizard::renderSidebar()
{
    ImGui::TextColored(ImVec4(0.20f, 0.30f, 0.65f, 1.0f), "COMMODORE 64");

    ImGui::TextDisabled("First-time setup");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const char* pageNames[] =
    {
        "1. Welcome",
        "2. System ROMs",
        "3. Peripherals",
        "4. Finish"
    };

    const int current = static_cast<int>(currentPage_);

    for (int i = 0; i < 4; ++i)
    {
        if (i == current)
            ImGui::TextColored(ImVec4(0.20f, 0.35f, 0.75f, 1.0f), "> %s", pageNames[i]);
        else if (i < current)
            ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "%s", pageNames[i]);
        else
            ImGui::TextDisabled("%s", pageNames[i]);

        ImGui::Spacing();
    }
}

void ROMSetupWizard::renderWelcomePage()
{
    ImGui::TextUnformatted("Welcome");
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextWrapped(
        "Welcome to the Commodore 64 Emulator "
        "first-time setup wizard.");

    ImGui::Spacing();

    ImGui::TextWrapped(
        "Before you can begin using the emulator, "
        "you must provide the required Commodore 64 "
        "system ROM images.");

    ImGui::Spacing();

    ImGui::TextWrapped(
        "This emulator does not include copyrighted "
        "Commodore firmware. You must provide your "
        "own legally obtained ROM files.");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextUnformatted("Required firmware:");

    ImGui::BulletText("BASIC ROM (8192 bytes)");
    ImGui::BulletText("KERNAL ROM (8192 bytes)");
    ImGui::BulletText("Character ROM (4096 bytes)");

    ImGui::Spacing();

    ImGui::TextWrapped(
        "Optional disk drive and printer firmware "
        "can also be installed during setup.");

    ImGui::Spacing();

    ImGui::TextDisabled("Click Next to begin.");
}

void ROMSetupWizard::renderPeripheralROMsPage()
{
    ImGui::TextUnformatted("Optional Peripheral ROMs");

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextWrapped(
        "Install firmware for supported disk drives "
        "and printers. This step is optional.");

    ImGui::Spacing();

    // Automatic ROM directory scanning.
    ImGui::BeginDisabled(static_cast<bool>(fileDialogResult_));

    if (ImGui::Button("Scan ROM Folder..."))
        browseForROMDirectory();

    ImGui::EndDisabled();

    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip(
            "Automatically identify and install missing "
            "system and peripheral ROMs from a selected "
            "directory.");
    }

    ImGui::Spacing();

    const float scale = ImGui::GetFontSize() / 16.0f;

    const ImGuiTableFlags tableFlags =
        ImGuiTableFlags_Borders |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_SizingStretchProp |
        ImGuiTableFlags_ScrollY;

    int readyCount = 0;
    int totalCount = 0;

    // Calculate peripheral installation progress.
    for (const auto& definition : ROMManager::getROMDefinitions())
    {
        if (definition.required)
            continue;

        ++totalCount;

        if (isROMReady(definition.type))
            ++readyCount;
    }

    // Scrollable peripheral firmware table.
    if (ImGui::BeginTable("PeripheralROMTable", 4, tableFlags, ImVec2(0.0f, 200.0f * scale)))
    {
        ImGui::TableSetupColumn("ROM");
        ImGui::TableSetupColumn("Size");
        ImGui::TableSetupColumn("Status");
        ImGui::TableSetupColumn("Action");

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (const auto& definition : ROMManager::getROMDefinitions())
        {
            if (definition.required)
                continue;

            const auto it = peripheralROMs_.find(definition.type);

            if (it != peripheralROMs_.end())
                renderROMRow(definition.type, it->second.path, it->second.ready);
            else
                renderROMRow(definition.type, "", false);
        }

        ImGui::EndTable();
    }

    ImGui::Spacing();

    ImGui::Text("%d of %d optional ROMs ready", readyCount, totalCount);

    const float progress = totalCount > 0 ? static_cast<float>(readyCount) / static_cast<float>(totalCount) : 0.0f;

    ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f));

    ImGui::Spacing();

    renderStatusMessages();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextWrapped(
        "Missing peripheral ROMs can be installed "
        "later using the emulator's ROM Manager.");

    ImGui::TextDisabled(
        "Click Next to continue.");
}

void ROMSetupWizard::renderFinishPage()
{
    ImGui::TextUnformatted("Setup Complete");

    ImGui::Separator();
    ImGui::Spacing();

    if (requiredROMsReady())
    {
        ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "Your Commodore 64 is ready!");

        ImGui::Spacing();

        ImGui::TextWrapped(
            "All required system firmware is available. "
            "Review the installation summary below.");
    }
    else
    {
        ImGui::TextColored(ImVec4(0.80f, 0.15f, 0.15f, 1.0f), "Required firmware is missing.");

        ImGui::TextWrapped(
            "Return to the System ROMs page to "
            "complete the installation.");
    }

    ImGui::Spacing();

    // Required firmware summary.
    renderSystemROMSummary();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Optional peripheral firmware summary.
    renderPeripheralSummary();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Managed ROM storage location.
    ImGui::TextUnformatted("Managed ROM Directory");

    const auto directory = userROMDirectory_.u8string();

    const std::string displayPath(directory.begin(), directory.end());

    ImGui::TextWrapped("%s", displayPath.c_str());

    if (ImGui::Button("Copy Path"))
    {
        if (SDL_SetClipboardText(displayPath.c_str()))
        {
            successMessage_ = "ROM directory copied to clipboard.";
            errorMessage_.clear();
        }
        else
        {
            errorMessage_ = std::string("Unable to copy path: ") + SDL_GetError();
            successMessage_.clear();
        }
    }

    ImGui::Spacing();

    renderStatusMessages();

    ImGui::Spacing();

    ImGui::TextWrapped(
        "Additional peripheral firmware can be "
        "installed later using the emulator's "
        "ROM Manager.");

    ImGui::Spacing();

    ImGui::TextDisabled("Click Launch Emulator to begin.");
}

void ROMSetupWizard::renderNavigation()
{
    const float scale = ImGui::GetFontSize() / 16.0f;
    const float buttonWidth = 100.0f * scale;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const bool finishPage = currentPage_ == Page::Finish;
    const float nextButtonWidth = finishPage ? 180.0f * scale : buttonWidth;

    // Cancel button on the left.
    ImGui::BeginDisabled(static_cast<bool>(fileDialogResult_));

    if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0)))
        cancelled_ = true;

    ImGui::EndDisabled();

    // Position navigation buttons on the right.
    ImGui::SameLine();

    const float availableWidth = ImGui::GetContentRegionAvail().x;
    const float requiredWidth = buttonWidth + nextButtonWidth + spacing;

    if (availableWidth > requiredWidth)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + availableWidth - requiredWidth);

    // Back button.
    ImGui::BeginDisabled(currentPage_ == Page::Welcome || static_cast<bool>(fileDialogResult_));

    if (ImGui::Button("Back", ImVec2(buttonWidth, 0)))
        goBack();

    ImGui::EndDisabled();

    ImGui::SameLine();

    ImGui::BeginDisabled(!canGoNext());

    if (ImGui::Button(finishPage ? "Launch Emulator" : "Next", ImVec2(nextButtonWidth, 0)))
        goNext();

    ImGui::EndDisabled();
}

bool ROMSetupWizard::canGoNext() const
{
    if (fileDialogResult_)
        return false;

    switch (currentPage_)
    {
        case Page::Welcome:
            return true;

        case Page::SystemROMs:
            return requiredROMsReady();

        case Page::PeripheralROMs:
            return true;

        case Page::Finish:
            return requiredROMsReady();
    }

    return false;
}

void ROMSetupWizard::goNext()
{
    if (!canGoNext())
        return;

    switch (currentPage_)
    {
        case Page::Welcome:
            currentPage_ = Page::SystemROMs;
            break;

        case Page::SystemROMs:
            currentPage_ = Page::PeripheralROMs;
            break;

        case Page::PeripheralROMs:
        {
            refreshROMStatus();

            errorMessage_.clear();
            successMessage_.clear();

            if (requiredROMsReady())
                currentPage_ = Page::Finish;
            else
            {
                currentPage_ = Page::SystemROMs;
                errorMessage_ =
                    "One or more required ROMs are "
                    "no longer valid.";
            }

            break;
        }

        case Page::Finish:
        {
            refreshROMStatus();

            if (requiredROMsReady())
            {
                completed_ = true;
            }
            else
            {
                currentPage_ = Page::SystemROMs;

                successMessage_.clear();

                errorMessage_ =
                    "One or more required ROMs are "
                    "no longer valid.";
            }

            break;
        }
    }
}

void ROMSetupWizard::goBack()
{
    switch (currentPage_)
    {
        case Page::Welcome:
            break;

        case Page::SystemROMs:
            currentPage_ = Page::Welcome;
            break;

        case Page::PeripheralROMs:
            currentPage_ = Page::SystemROMs;
            break;

        case Page::Finish:
            currentPage_ = Page::PeripheralROMs;
            break;
    }
}

void ROMSetupWizard::refreshROMStatus()
{
    std::string error;

    basicReady_ = ROMManager::validateROMForType(ROMType::BASIC, basicROM_, error);
    kernalReady_ = ROMManager::validateROMForType(ROMType::KERNAL, kernalROM_, error);
    characterReady_ = ROMManager::validateROMForType(ROMType::Character, characterROM_, error);

    refreshPeripheralROMStatus();
}

void SDLCALL ROMSetupWizard::fileDialogCallback(void* userdata, const char* const* filelist, int filter)
{
    (void)filter;

    // Keep the dialog state alive until the callback finishes.
    std::unique_ptr<std::shared_ptr<FileDialogResult>> holder(static_cast<std::shared_ptr<FileDialogResult>*>(userdata));

    const auto& result = *holder;

    try
    {
        if (!filelist)
        {
            result->error = SDL_GetError();

            if (result->error.empty())
                result->error = "Unable to select ROM file.";
        }
        else if (filelist[0])
        {
            result->selectedPath = filelist[0];
        }
    }
    catch (...)
    {
        // Prevent exceptions from escaping the SDL callback.
    }

    result->completed.store(true, std::memory_order_release);
}

void ROMSetupWizard::browseForROM(ROMType type)
{
    // Only allow one active native dialog.
    if (fileDialogResult_)
        return;

    errorMessage_.clear();
    successMessage_.clear();

    selectedROMType_ = type;
    dialogMode_ = DialogMode::ROMFile;

    fileDialogResult_ = std::make_shared<FileDialogResult>();

    auto* callbackData = new std::shared_ptr<FileDialogResult>(fileDialogResult_);

    SDL_ShowOpenFileDialog(fileDialogCallback, callbackData, setupWindow_, nullptr, 0, nullptr, false);
}

void ROMSetupWizard::processFileDialog()
{
    if (!fileDialogResult_)
        return;

    if (!fileDialogResult_->completed.load(std::memory_order_acquire))
        return;

    const std::string selectedPath = fileDialogResult_->selectedPath;
    const std::string error = fileDialogResult_->error;

    fileDialogResult_.reset();

    if (!error.empty())
    {
        errorMessage_ = error;
        return;
    }

    // An empty path indicates cancellation.
    if (selectedPath.empty())
        return;

    switch (dialogMode_)
    {
        case DialogMode::ROMFile:
            installROM(selectedROMType_, selectedPath);
            break;

        case DialogMode::ROMDirectory:
            scanROMDirectory(selectedPath);
            break;
    }
}

void ROMSetupWizard::installROM(ROMType type, const std::string& path)
{
    errorMessage_.clear();
    successMessage_.clear();

    const auto& definition = ROMManager::getROMDefinition(type);

    const std::filesystem::path source = std::filesystem::path(std::u8string(path.begin(), path.end()));

    std::string installedPath;
    std::string error;

    if (!ROMManager::importROM(type, source, userROMDirectory_, installedPath, error, true))
    {
        errorMessage_ = error;
        return;
    }

    updateROMPath(type, installedPath);

    refreshROMStatus();

    successMessage_ = std::string(definition.name) + " ROM installed successfully.";
}

void ROMSetupWizard::refreshPeripheralROMStatus()
{
    for (const auto& definition : ROMManager::getROMDefinitions())
    {
        // Required system ROMs are managed separately.
        if (definition.required)
            continue;

        auto& status = peripheralROMs_[definition.type];

        if (status.path.empty())
            status.path = ROMManager::findROM(definition.type, "", userROMDirectory_);

        std::string error;

        status.ready = ROMManager::validateROMForType(definition.type, status.path, error);
    }
}

void ROMSetupWizard::updateROMPath(ROMType type, const std::string& path)
{
    switch (type)
    {
        case ROMType::BASIC:
            basicROM_ = path;
            break;

        case ROMType::KERNAL:
            kernalROM_ = path;
            break;

        case ROMType::Character:
            characterROM_ = path;
            break;

        default:
            peripheralROMs_[type].path = path;
            break;
    }
}

void ROMSetupWizard::renderStatusMessages()
{
    if (fileDialogResult_)
    {
        ImGui::TextDisabled(dialogMode_ == DialogMode::ROMDirectory ? "Waiting for folder selection..." : "Waiting for file selection...");
        return;
    }

    if (!successMessage_.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, errorMessage_.empty() ? ImVec4(0.15f, 0.55f, 0.20f, 1.0f) : ImVec4(0.75f, 0.35f, 0.10f, 1.0f));
        ImGui::TextWrapped("%s", successMessage_.c_str());
        ImGui::PopStyleColor();
    }

    if (!errorMessage_.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.15f, 0.15f, 1.0f));
        ImGui::TextWrapped("%s", errorMessage_.c_str());
        ImGui::PopStyleColor();
    }
}

void ROMSetupWizard::renderROMRow(ROMType type, const std::string& path, bool ready)
{
    const auto& definition = ROMManager::getROMDefinition(type);

    ImGui::PushID(static_cast<int>(type));

    ImGui::TableNextRow();

    // ROM name.
    ImGui::TableSetColumnIndex(0);

    ImGui::TextUnformatted(definition.name);

    // Accepted file sizes.
    ImGui::TableSetColumnIndex(1);

    std::string sizes;

    for (const auto size : definition.acceptedSizes)
    {
        if (!sizes.empty())
            sizes += " / ";

        sizes += std::to_string(size / 1024);
    }

    sizes += " KB";

    ImGui::TextUnformatted(sizes.c_str());

    // Installation status.
    ImGui::TableSetColumnIndex(2);

    if (ready)
        ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "Ready");
    else if (!path.empty())
        ImGui::TextColored(ImVec4(0.80f, 0.15f, 0.15f, 1.0f), "Invalid");
    else if (definition.required)
        ImGui::TextColored(ImVec4(0.75f, 0.35f, 0.10f, 1.0f), "Missing");
    else
        ImGui::TextDisabled("Missing");

    if (!path.empty() && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", path.c_str());

    // Installation button.
    ImGui::TableSetColumnIndex(3);

    ImGui::BeginDisabled(
        static_cast<bool>(fileDialogResult_));

    if (ImGui::Button(ready ? "Replace..." : "Browse..."))
        browseForROM(type);

    ImGui::EndDisabled();

    ImGui::PopID();
}

void ROMSetupWizard::renderSystemROMsPage()
{
    ImGui::TextUnformatted("Required System ROMs");

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextWrapped(
        "Select individual ROM files or scan a folder "
        "containing your Commodore 64 firmware. "
        "All three system ROMs must be available "
        "before continuing.");

    ImGui::Spacing();

    ImGui::BeginDisabled(static_cast<bool>(fileDialogResult_));

    if (ImGui::Button("Scan ROM Folder..."))
        browseForROMDirectory();

    ImGui::EndDisabled();

    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip(
            "Automatically identify and install missing "
            "system ROMs from a selected directory.");
    }

    ImGui::Spacing();

    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("RequiredROMTable", 4, tableFlags))
    {
        ImGui::TableSetupColumn("ROM");
        ImGui::TableSetupColumn("Size");
        ImGui::TableSetupColumn("Status");
        ImGui::TableSetupColumn("Action");

        ImGui::TableHeadersRow();

        renderROMRow(ROMType::BASIC, basicROM_, basicReady_);
        renderROMRow(ROMType::KERNAL, kernalROM_, kernalReady_);
        renderROMRow(ROMType::Character, characterROM_, characterReady_);

        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Calculate setup progress.
    const int readyCount = static_cast<int>(basicReady_) + static_cast<int>(kernalReady_) + static_cast<int>(characterReady_);

    ImGui::Text("%d of 3 required ROMs ready", readyCount);
    ImGui::ProgressBar(static_cast<float>(readyCount) / 3.0f, ImVec2(-1.0f, 0.0f));
    ImGui::Spacing();

    renderStatusMessages();

    ImGui::Spacing();

    if (requiredROMsReady())
        ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "All required ROMs are ready.");
    else
        ImGui::TextWrapped("Install the remaining required ROMs "
                            "to continue.");
}

void ROMSetupWizard::browseForROMDirectory()
{
    // Only allow one active native dialog.
    if (fileDialogResult_)
        return;

    errorMessage_.clear();
    successMessage_.clear();

    dialogMode_ = DialogMode::ROMDirectory;

    fileDialogResult_ = std::make_shared<FileDialogResult>();
    auto* callbackData = new std::shared_ptr<FileDialogResult>(fileDialogResult_);

    SDL_ShowOpenFolderDialog(fileDialogCallback, callbackData, setupWindow_, nullptr, false);
}

bool ROMSetupWizard::isROMReady(ROMType type) const
{
    switch (type)
    {
        case ROMType::BASIC:
            return basicReady_;

        case ROMType::KERNAL:
            return kernalReady_;

        case ROMType::Character:
            return characterReady_;

        default:
        {
            const auto it = peripheralROMs_.find(type);
            return it != peripheralROMs_.end() && it->second.ready;
        }
    }
}

void ROMSetupWizard::scanROMDirectory(const std::string& directory)
{
    errorMessage_.clear();
    successMessage_.clear();

    try
    {
        const std::filesystem::path sourceDirectory = std::filesystem::path(std::u8string(directory.begin(), directory.end()));

        refreshROMStatus();

        const auto candidates = ROMManager::scanROMDirectory(sourceDirectory);

        int installedCount = 0;
        int skippedCount = 0;
        int failedCount = 0;

        int requiredInstalled = 0;
        int optionalInstalled = 0;

        std::string failures;

        for (const auto& candidate : candidates)
        {
            const auto& definition = ROMManager::getROMDefinition(candidate.type);

            // Preserve existing valid firmware.
            if (isROMReady(candidate.type))
            {
                ++skippedCount;
                continue;
            }

            std::string installedPath;
            std::string error;

            if (!ROMManager::importROM(candidate.type, candidate.source, userROMDirectory_, installedPath, error, true))
            {
                ++failedCount;
                failures += std::string(definition.name) + ": " + error + "\n";
                continue;
            }

            updateROMPath(candidate.type, installedPath);

            ++installedCount;

            if (definition.required)
                ++requiredInstalled;
            else
                ++optionalInstalled;
        }

        refreshROMStatus();

        if (candidates.empty())
        {
            errorMessage_ =
                "No unambiguous ROM images were "
                "identified in the selected folder.";

            return;
        }

        successMessage_ =
            "Folder scan complete: " +
            std::to_string(installedCount) +
            " installed, " +
            std::to_string(skippedCount) +
            " already available, " +
            std::to_string(failedCount) +
            " failed.";

        if (installedCount > 0)
        {
            successMessage_ += "\nSystem ROMs installed: " + std::to_string(requiredInstalled) + "\nPeripheral ROMs installed: " +
                std::to_string(optionalInstalled);
        }

        if (failedCount > 0)
            errorMessage_ = "Some ROMs could not be installed:\n\n" + failures;
    }
    catch (const std::exception& error)
    {
        refreshROMStatus();
        errorMessage_ = std::string("Unable to scan ROM folder:\n\n") + error.what();
    }
}


void ROMSetupWizard::renderSystemROMSummary()
{
    ImGui::TextUnformatted("Required System Firmware");

    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("SystemROMSummary", 2, tableFlags))
    {
        ImGui::TableSetupColumn("ROM");
        ImGui::TableSetupColumn("Status");

        ImGui::TableHeadersRow();

        for (const auto& definition : ROMManager::getROMDefinitions())
        {
            if (!definition.required)
                continue;

            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);

            ImGui::TextUnformatted(definition.name);

            ImGui::TableSetColumnIndex(1);

            if (isROMReady(definition.type))
                ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "Ready");
            else
                ImGui::TextColored(ImVec4(0.80f, 0.15f, 0.15f, 1.0f), "Not Ready");
        }

        ImGui::EndTable();
    }
}

void ROMSetupWizard::renderDeviceSummary(const char* deviceName, std::initializer_list<ROMType> requiredROMs)
{
    int readyCount = 0;

    const int totalCount = static_cast<int>(requiredROMs.size());

    for (const auto type : requiredROMs)
    {
        if (isROMReady(type))
            ++readyCount;
    }

    ImGui::TableNextRow();

    // Device name.
    ImGui::TableSetColumnIndex(0);

    ImGui::TextUnformatted(deviceName);

    // Installed firmware count.
    ImGui::TableSetColumnIndex(1);

    ImGui::Text("%d / %d", readyCount, totalCount);

    // Device readiness.
    ImGui::TableSetColumnIndex(2);

    if (totalCount > 0 && readyCount == totalCount)
        ImGui::TextColored(ImVec4(0.15f, 0.55f, 0.20f, 1.0f), "Ready");
    else if (readyCount > 0)
        ImGui::TextColored(ImVec4(0.75f, 0.35f, 0.10f, 1.0f), "Incomplete");
    else
        ImGui::TextDisabled("Not Installed");
}

void ROMSetupWizard::renderPeripheralSummary()
{
    ImGui::TextUnformatted("Optional Peripheral Firmware");

    const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("PeripheralSummary", 3, tableFlags))
    {
        ImGui::TableSetupColumn("Device");
        ImGui::TableSetupColumn("ROMs");
        ImGui::TableSetupColumn("Status");

        ImGui::TableHeadersRow();

        renderDeviceSummary(
            "Commodore 1541",
            {
                ROMType::D1541Lo,
                ROMType::D1541Hi
            });

        renderDeviceSummary(
            "Commodore 1571",
            {
                ROMType::D1571
            });

        renderDeviceSummary(
            "Commodore 1581",
            {
                ROMType::D1581
            });

        renderDeviceSummary(
            "Commodore 2031",
            {
                ROMType::D2031Lo,
                ROMType::D2031Hi
            });

        renderDeviceSummary(
            "Commodore 4040",
            {
                ROMType::D4040FDC,
                ROMType::D4040Lo,
                ROMType::D4040Hi1,
                ROMType::D4040Hi2
            });

        renderDeviceSummary("MPS-803 Printer",
            {
                ROMType::MPS803
            });

        ImGui::EndTable();
    }
}
