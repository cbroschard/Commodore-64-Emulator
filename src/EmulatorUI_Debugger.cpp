// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "EmulatorUI.h"

void EmulatorUI::drawDebugger(const MediaViewState& v)
{
    if (!showDebugger_)
        return;

    ImGui::SetNextWindowSize(ImVec2(600.0f, 400.0f), ImGuiCond_FirstUseEver
    );

    if (ImGui::Begin("Debugger", &showDebugger_))
    {
        ImGui::TextUnformatted("Commodore 64 Debugger");

        ImGui::Separator();

        ImGui::Text("Status: %s", v.paused ? "Paused" : "Running");

        if (ImGui::Button(v.paused ? "Resume" : "Pause"))
            push(UiCommand::Type::TogglePause);

        ImGui::SameLine();

        ImGui::BeginDisabled(!v.paused);

        if (ImGui::Button("Step Instruction"))
            push(UiCommand::Type::StepInstruction);

        ImGui::EndDisabled();

        ImGui::Separator();

        if (ImGui::BeginTabBar("DebuggerTabs"))
        {
            if (ImGui::BeginTabItem("CPU Registers"))
            {
                drawCPURegisters(v);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Hardware"))
            {
                drawHardwareRegisters(v);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }

    ImGui::End();
}

void EmulatorUI::drawCPURegisters(const MediaViewState& v)
{
    const auto& cpu = v.debugger.cpu;

    if (!cpu.available)
        ImGui::TextUnformatted("CPU state unavailable.");
    else
    {
        ImGui::TextUnformatted("MOS 6510 Processor");

        ImGui::Separator();

        ImGui::Text("Program Counter:   $%04X", static_cast<unsigned>(cpu.pc));
        ImGui::Text("Accumulator (A):   $%02X", static_cast<unsigned>(cpu.a));
        ImGui::Text("X Register:        $%02X", static_cast<unsigned>(cpu.x));
        ImGui::Text("Y Register:        $%02X", static_cast<unsigned>(cpu.y));
        ImGui::Text("Stack Pointer:     $%02X", static_cast<unsigned>(cpu.sp));
        ImGui::Text("Processor Status:  $%02X", static_cast<unsigned>(cpu.sr));

        ImGui::Separator();

        ImGui::TextUnformatted("Processor Flags");

        ImGui::TextUnformatted("N V U B D I Z C");

        ImGui::Text("%d %d %d %d %d %d %d %d",
                (cpu.sr >> 7) & 1,
                (cpu.sr >> 6) & 1,
                (cpu.sr >> 5) & 1,
                (cpu.sr >> 4) & 1,
                (cpu.sr >> 3) & 1,
                (cpu.sr >> 2) & 1,
                (cpu.sr >> 1) & 1,
                cpu.sr & 1);

        ImGui::Separator();

        ImGui::Text("Total Cycles: %u", static_cast<unsigned>(cpu.totalCycles));
        ImGui::Text("Instruction Boundary: %s", cpu.instructionBoundary ? "Yes" : "No");
    }
}

void EmulatorUI::drawHardwareRegisters(const MediaViewState& v)
{
    if (ImGui::BeginTabBar("HardwareTabs"))
    {
        if (ImGui::BeginTabItem("VIC-II"))
        {
            drawVICRegisters(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("SID"))
        {
            drawSIDRegisters(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("CIA 1"))
        {
            drawCIA1Registers(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("CIA 2"))
        {
            drawCIA2Registers(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("REU"))
        {
            drawREURegisters(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("PLA"))
        {
            drawPLARegisters(v);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void EmulatorUI::drawVICRegisters(const MediaViewState& v)
{
    const auto& vic = v.debugger.vic;

    if (!vic.available)
    {
        ImGui::TextUnformatted("VIC-II state unavailable.");
        return;
    }

    ImGui::TextUnformatted("VIC-II Video Controller");

    ImGui::Separator();

    ImGui::TextUnformatted("Raster Timing");

    ImGui::Text("Raster Line: %u", static_cast<unsigned>(vic.rasterLine));
    ImGui::Text("Raster Cycle: %u", static_cast<unsigned>(vic.rasterCycle));
    ImGui::Text("Raster IRQ Target: %u", static_cast<unsigned>(vic.rasterCompare));

    ImGui::Text("Bad Line: %s", vic.badLine ? "Yes" : "No");

    ImGui::Separator();

    ImGui::TextUnformatted("Display Configuration");

    ImGui::Text("Display Enabled: %s", vic.displayEnabled ? "Yes" : "No");
    ImGui::Text("Bitmap Mode: %s", vic.bitmapMode ? "Yes" : "No");
    ImGui::Text("Multicolor Mode: %s", vic.multicolorMode ? "Yes" : "No");
    ImGui::Text("Extended Color Mode: %s", vic.extendedColorMode ? "Yes" : "No");

    ImGui::Text("X Scroll: %u", static_cast<unsigned>(vic.xScroll));
    ImGui::Text("Y Scroll: %u", static_cast<unsigned>(vic.yScroll));

    ImGui::Separator();

    ImGui::TextUnformatted("Memory Configuration");

    ImGui::Text("VIC Bank Base:     $%04X", static_cast<unsigned>(vic.vicBank));
    ImGui::Text("Screen Memory:     $%04X", static_cast<unsigned>(vic.screenAddress));
    ImGui::Text("Character Memory:  $%04X", static_cast<unsigned>(vic.characterAddress));
    ImGui::Text("Bitmap Memory:     $%04X", static_cast<unsigned>(vic.bitmapAddress));

    ImGui::Separator();

    ImGui::TextUnformatted("Colors");

    ImGui::Text("Border Color:     $%02X", static_cast<unsigned>(vic.borderColor));
    ImGui::Text("Background Color: $%02X", static_cast<unsigned>(vic.backgroundColor));

    ImGui::Separator();

    ImGui::TextUnformatted("Interrupts");

    ImGui::Text("IRQ Status: $%02X", static_cast<unsigned>(vic.irqStatus));
    ImGui::Text("IRQ Mask:   $%02X", static_cast<unsigned>(vic.irqMask));
    ImGui::Text("IRQ Asserted: %s", vic.irqAsserted ? "Yes" : "No");

    ImGui::Separator();

    ImGui::TextUnformatted("Bus Arbitration");

    ImGui::Text("BA:  %s", vic.ba ? "High" : "Low");
    ImGui::Text("AEC: %s", vic.aec ? "High" : "Low");
}

void EmulatorUI::drawSIDRegisters(const MediaViewState& v)
{

}

void EmulatorUI::drawCIA1Registers(const MediaViewState& v)
{

}

void EmulatorUI::drawCIA2Registers(const MediaViewState& v)
{

}

void EmulatorUI::drawREURegisters(const MediaViewState& v)
{

}

void EmulatorUI::drawPLARegisters(const MediaViewState& v)
{

}
