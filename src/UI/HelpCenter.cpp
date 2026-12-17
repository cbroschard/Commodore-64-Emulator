// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <algorithm>
#include <cctype>
#include <string>
#include "UI/HelpCenter.h"
#include "UI/HelpContent.h"
#include "imgui/imgui.h"

void HelpCenter::open()
{
    windowOpen_ = true;
}

bool HelpCenter::matchesSearch(const char* text, const char* search) const
{
    if (!search || search[0] == '\0')
        return true;

    if (!text)
        return false;

    std::string haystack(text);
    std::string needle(search);

    auto lower = [](unsigned char c)
    {
        return static_cast<char>(std::tolower(c));
    };

    std::transform(haystack.begin(), haystack.end(), haystack.begin(), lower);
    std::transform(needle.begin(), needle.end(), needle.begin(), lower);

    return haystack.find(needle) != std::string::npos;
}

void HelpCenter::drawNavigation()
{
    const auto& topics = HelpContent::getTopics();

    std::string previousCategory;
    bool found = false;

    for (std::size_t i = 0; i < topics.size(); ++i)
    {
        const auto& topic = topics[i];

        const bool matches =
            matchesSearch(topic.category, searchBuffer_) ||
            matchesSearch(topic.title, searchBuffer_) ||
            matchesSearch(topic.description, searchBuffer_) ||
            matchesSearch(topic.instructions, searchBuffer_) ||
            matchesSearch(topic.example, searchBuffer_) ||
            matchesSearch(topic.notes, searchBuffer_);

        if (!matches)
            continue;

        found = true;

        if (previousCategory != topic.category)
        {
            ImGui::Spacing();
            ImGui::SeparatorText(topic.category);

            previousCategory = topic.category;
        }

        ImGui::PushID(static_cast<int>(i));

        if (ImGui::Selectable(topic.title, selectedTopic_ == i))
            selectedTopic_ = i;

        // Show the full topic title if it is clipped.
        if (ImGui::IsItemHovered() && ImGui::CalcTextSize(topic.title).x > ImGui::GetItemRectSize().x)
            ImGui::SetTooltip("%s", topic.title);

        ImGui::PopID();
    }

    if (!found)
        ImGui::TextDisabled("No matching topics.");
}

void HelpCenter::drawSelectedTopic()
{
    const auto& topics = HelpContent::getTopics();

    if (selectedTopic_ >= topics.size())
        selectedTopic_ = 0;

    const auto& topic = topics[selectedTopic_];

    ImGui::TextDisabled("%s", topic.category);

    ImGui::Spacing();

    ImGui::TextUnformatted(topic.title);

    ImGui::Separator();

    ImGui::Spacing();

    ImGui::TextWrapped("%s", topic.description);

    ImGui::Spacing();
    ImGui::Spacing();

    ImGui::SeparatorText("Instructions");

    ImGui::TextWrapped("%s", topic.instructions);

    if (topic.example && topic.example[0] != '\0')
    {
        ImGui::Spacing();

        ImGui::SeparatorText("Example");

        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));

        ImGui::BeginChild("ExampleBlock", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                          ImGuiWindowFlags_NoScrollbar);

        ImGui::TextUnformatted(topic.example);

        ImGui::EndChild();

        ImGui::PopStyleColor();

        if (ImGui::SmallButton("Copy Example"))
            ImGui::SetClipboardText(topic.example);
    }

    if (topic.notes && topic.notes[0] != '\0')
    {
        ImGui::Spacing();

        ImGui::SeparatorText("Additional Information");

        ImGui::TextWrapped("%s", topic.notes);
    }
}

void HelpCenter::draw()
{
    if (!windowOpen_)
        return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float width = std::min(1000.0f, viewport->WorkSize.x * 0.95f);
    const float height = std::min(680.0f, viewport->WorkSize.y * 0.90f);

    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_FirstUseEver);

    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

    if (ImGui::Begin("C64 Emulator - Help Center", &windowOpen_))
    {
        ImGui::TextUnformatted("Commodore 64 Emulator Documentation");

        ImGui::Spacing();

        ImGui::SetNextItemWidth(-1.0f);

        const bool searchChanged = ImGui::InputTextWithHint("##HelpSearch", "Search documentation...", searchBuffer_, sizeof(searchBuffer_));

        if (searchChanged)
        {
            const auto& topics = HelpContent::getTopics();

            for (std::size_t i = 0; i < topics.size(); ++i)
            {
                const auto& topic = topics[i];

                if (matchesSearch(topic.category, searchBuffer_) ||
                    matchesSearch(topic.title, searchBuffer_) ||
                    matchesSearch(topic.description, searchBuffer_) ||
                    matchesSearch(topic.instructions, searchBuffer_) ||
                    matchesSearch(topic.example, searchBuffer_) ||
                    matchesSearch(topic.notes, searchBuffer_))
                {
                    selectedTopic_ = i;
                    break;
                }
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const float footerHeight = ImGui::GetFrameHeightWithSpacing() + 8.0f;

        // Calculate navigation width based on actual text size.
        float longestTitleWidth = 0.0f;

        for (const auto& topic : HelpContent::getTopics())
        {
            longestTitleWidth = std::max(longestTitleWidth, ImGui::CalcTextSize(topic.title).x);
            longestTitleWidth = std::max(longestTitleWidth, ImGui::CalcTextSize(topic.category).x);
        }

        // Allow additional room for padding and the scrollbar.
        const float requiredNavigationWidth = longestTitleWidth + ImGui::GetStyle().ScrollbarSize + (ImGui::GetStyle().WindowPadding.x * 4.0f) +
            30.0f;

        const float navigationWidth = std::min(std::max(300.0f, requiredNavigationWidth), ImGui::GetContentRegionAvail().x * 0.45f);

        // Left navigation panel.
        ImGui::BeginChild("HelpNavigation", ImVec2(navigationWidth, -footerHeight), ImGuiChildFlags_Borders);

        drawNavigation();

        ImGui::EndChild();

        ImGui::SameLine();

        // Right documentation panel.
        ImGui::BeginChild("HelpDocumentation", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_Borders);

        drawSelectedTopic();

        ImGui::EndChild();

        ImGui::Separator();

        if (ImGui::Button("Close"))
            windowOpen_ = false;
    }

    ImGui::End();
}
