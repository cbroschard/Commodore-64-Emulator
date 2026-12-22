// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cstdio>
#include <cstring>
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

            if (ImGui::BeginTabItem("Disassembly"))
            {
                drawDisassembly(v);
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

void EmulatorUI::drawDisassembly(const MediaViewState& v)
{
    const auto& disassembly = v.debugger.disassembly;

    ImGui::TextUnformatted("MOS 6510 Disassembly");

    ImGui::Separator();

    if (!v.debugger.cpu.available)
    {
        ImGui::TextUnformatted("CPU state unavailable.");
        return;
    }

    ImGui::Text("Program Counter: $%04X", static_cast<unsigned>(disassembly.currentPC));

    ImGui::Text("Instruction Boundary: %s", v.debugger.cpu.instructionBoundary ? "Yes" : "No");

    if (!v.debugger.cpu.instructionBoundary)
    {
        ImGui::TextWrapped("CPU is between instruction boundaries. " "The displayed instructions may not be aligned.");
    }

    ImGui::Separator();

    if (!disassembly.available)
    {
        ImGui::TextWrapped("Disassembly unavailable for the current memory region.");
        return;
    }

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("CPUDisassemblyTable", 2, flags, ImVec2(0.0f, 0.0f)))
    {
        ImGui::TableSetupColumn("PC", ImGuiTableColumnFlags_WidthFixed, 30.0f);
        ImGui::TableSetupColumn("Disassembly", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (const auto& line : disassembly.lines)
        {
            ImGui::TableNextRow();

            // Highlight the next instruction
            if (line.currentInstruction)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(40, 100, 50, 150));

            // Program counter indicator
            ImGui::TableSetColumnIndex(0);

            if (line.currentInstruction)
                ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), ">");

            // Disassembled instruction
            ImGui::TableSetColumnIndex(1);

            if (line.currentInstruction)
                ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "%s", line.text.c_str());
            else
                ImGui::TextUnformatted(line.text.c_str());
        }

        ImGui::EndTable();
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

void EmulatorUI::drawVICRawRegisters(const MediaViewState& v)
{
    const auto& vic = v.debugger.vic;

    static constexpr const char* registerNames[] =
    {
        "Sprite 0 X Position",          // $D000
        "Sprite 0 Y Position",          // $D001
        "Sprite 1 X Position",          // $D002
        "Sprite 1 Y Position",          // $D003
        "Sprite 2 X Position",          // $D004
        "Sprite 2 Y Position",          // $D005
        "Sprite 3 X Position",          // $D006
        "Sprite 3 Y Position",          // $D007
        "Sprite 4 X Position",          // $D008
        "Sprite 4 Y Position",          // $D009
        "Sprite 5 X Position",          // $D00A
        "Sprite 5 Y Position",          // $D00B
        "Sprite 6 X Position",          // $D00C
        "Sprite 6 Y Position",          // $D00D
        "Sprite 7 X Position",          // $D00E
        "Sprite 7 Y Position",          // $D00F

        "Sprite X Position MSB",        // $D010
        "Control Register 1",           // $D011
        "Raster Counter / IRQ Target",  // $D012
        "Light Pen X Position",         // $D013
        "Light Pen Y Position",         // $D014
        "Sprite Enable",                // $D015
        "Control Register 2",           // $D016
        "Sprite Y Expansion",           // $D017
        "Memory Pointers",              // $D018
        "Interrupt Status",             // $D019
        "Interrupt Enable",             // $D01A
        "Sprite Priority",              // $D01B
        "Sprite Multicolor Enable",     // $D01C
        "Sprite X Expansion",           // $D01D
        "Sprite-Sprite Collision",      // $D01E
        "Sprite-Background Collision",  // $D01F

        "Border Color",                 // $D020
        "Background Color 0",           // $D021
        "Background Color 1",           // $D022
        "Background Color 2",           // $D023
        "Background Color 3",           // $D024
        "Sprite Multicolor 0",          // $D025
        "Sprite Multicolor 1",          // $D026

        "Sprite 0 Color",               // $D027
        "Sprite 1 Color",               // $D028
        "Sprite 2 Color",               // $D029
        "Sprite 3 Color",               // $D02A
        "Sprite 4 Color",               // $D02B
        "Sprite 5 Color",               // $D02C
        "Sprite 6 Color",               // $D02D
        "Sprite 7 Color"                // $D02E
    };

    static_assert(sizeof(registerNames) / sizeof(registerNames[0]) == 0x2F, "Incorrect VIC-II register description count");

    ImGui::TextUnformatted("VIC-II Registers ($D000-$D02E)");

    ImGui::Separator();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;

    if (ImGui::BeginTable("VICRawRegisterTable", 5, flags, ImVec2(0.0f, 0.0f)))
    {
        ImGui::TableSetupColumn("Address");
        ImGui::TableSetupColumn("Hex");
        ImGui::TableSetupColumn("Decimal");
        ImGui::TableSetupColumn("Binary");
        ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i <= 0x2E; ++i)
        {
            const uint8_t value = vic.registers[i];

            char binary[9];

            for (int bit = 0; bit < 8; ++bit)
                binary[bit] = ((value >> (7 - bit)) & 1) ? '1' : '0';

            binary[8] = '\0';

            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::Text("$%04X", static_cast<unsigned>(0xD000 + i));

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("$%02X", static_cast<unsigned>(value));

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", static_cast<unsigned>(value));

            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(binary);

            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(registerNames[i]);
        }

        ImGui::EndTable();
    }
}

void EmulatorUI::drawVICRegisters(const MediaViewState& v)
{
    if (!v.debugger.vic.available)
    {
        ImGui::TextUnformatted("VIC-II state unavailable.");
        return;
    }

    if (ImGui::BeginTabBar("VICInspectorTabs"))
    {
        if (ImGui::BeginTabItem("Overview"))
        {
            drawVICOverview(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Raw Registers"))
        {
            drawVICRawRegisters(v);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Sprites"))
        {
            drawVICSprites(v);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void EmulatorUI::drawVICSprites(const MediaViewState& v)
{
    const auto& vic = v.debugger.vic;
    const auto& regs = vic.registers;

    if (!vic.available)
    {
        ImGui::TextUnformatted("VIC-II state unavailable.");
        return;
    }

    ImGui::TextUnformatted("VIC-II Hardware Sprites");

    ImGui::Separator();

    // Shared sprite registers
    const uint8_t xMSB       = regs[0x10];
    const uint8_t enabled    = regs[0x15];
    const uint8_t yExpansion = regs[0x17];
    const uint8_t priority   = regs[0x1B];
    const uint8_t multicolor = regs[0x1C];
    const uint8_t xExpansion = regs[0x1D];

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("VICSpriteTable", 9, flags))
    {
        ImGui::TableSetupColumn("Sprite");
        ImGui::TableSetupColumn("Enabled");
        ImGui::TableSetupColumn("X");
        ImGui::TableSetupColumn("Y");
        ImGui::TableSetupColumn("Color");
        ImGui::TableSetupColumn("Multicolor");
        ImGui::TableSetupColumn("Expand X");
        ImGui::TableSetupColumn("Expand Y");
        ImGui::TableSetupColumn("Priority");

        ImGui::TableHeadersRow();

        for (int i = 0; i < 8; ++i)
        {
            const uint8_t mask = static_cast<uint8_t>(1u << i);
            const uint16_t x = static_cast<uint16_t>(regs[i * 2]) |((xMSB & mask) ? 0x100 : 0x000);
            const uint8_t y = regs[i * 2 + 1];
            const uint8_t color = regs[0x27 + i] & 0x0F;

            ImGui::TableNextRow();

            // Sprite number
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%d", i);

            // Enabled
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted((enabled & mask) ? "Yes" : "No");

            // X coordinate
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", static_cast<unsigned>(x));

            // Y coordinate
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%u", static_cast<unsigned>(y));

            // Sprite color
            ImGui::TableSetColumnIndex(4);

            ImGui::PushID(i);
            drawC64Color(color);
            ImGui::PopID();

            // Multicolor
            ImGui::TableSetColumnIndex(5);
            ImGui::TextUnformatted((multicolor & mask) ? "Yes" : "No");

            // X expansion
            ImGui::TableSetColumnIndex(6);
            ImGui::TextUnformatted((xExpansion & mask) ? "Yes" : "No");

            // Y expansion
            ImGui::TableSetColumnIndex(7);
            ImGui::TextUnformatted((yExpansion & mask) ? "Yes" : "No");

            // Background priority
            ImGui::TableSetColumnIndex(8);
            ImGui::TextUnformatted((priority & mask) ? "Behind" : "Front");
        }

        ImGui::EndTable();
    }

    ImGui::Separator();

    ImGui::TextUnformatted("Shared Sprite Colors");

    ImGui::PushID("SpriteMulticolor0");
    ImGui::TextUnformatted("Multicolor 0:");
    ImGui::SameLine(170.0f);
    drawC64Color(regs[0x25]);
    ImGui::PopID();

    ImGui::PushID("SpriteMulticolor1");
    ImGui::TextUnformatted("Multicolor 1:");
    ImGui::SameLine(170.0f);
    drawC64Color(regs[0x26]);
    ImGui::PopID();

    ImGui::Separator();

    // Collision registers
    ImGui::TextUnformatted("Sprite Collisions");

    ImGui::Text("Sprite-Sprite:     $%02X", static_cast<unsigned>(regs[0x1E]));
    ImGui::Text("Sprite-Background: $%02X", static_cast<unsigned>(regs[0x1F]));
}

void EmulatorUI::drawVICOverview(const MediaViewState& v)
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

    ImGui::Separator();

    ImGui::TextUnformatted("Colors");

    static constexpr const char* colorLabels[] =
    {
        "Border Color",
        "Background Color 0",
        "Background Color 1",
        "Background Color 2",
        "Background Color 3"
    };

    for (int i = 0; i < 5; ++i)
    {
        ImGui::PushID(i);

        ImGui::TextUnformatted(colorLabels[i]);
        ImGui::SameLine(170.0f);

        drawC64Color(vic.registers[0x20 + i]);

        ImGui::PopID();
    }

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

void EmulatorUI::drawC64Color(uint8_t color)
{
    static constexpr const char* colorNames[16] =
    {
        "Black",
        "White",
        "Red",
        "Cyan",
        "Purple",
        "Green",
        "Blue",
        "Yellow",
        "Orange",
        "Brown",
        "Light Red",
        "Dark Gray",
        "Gray",
        "Light Green",
        "Light Blue",
        "Light Gray"
    };

    static const ImVec4 palette[16] =
    {
        ImVec4(0.000f, 0.000f, 0.000f, 1.0f),
        ImVec4(1.000f, 1.000f, 1.000f, 1.0f),
        ImVec4(0.506f, 0.200f, 0.220f, 1.0f),
        ImVec4(0.459f, 0.808f, 0.784f, 1.0f),
        ImVec4(0.557f, 0.235f, 0.592f, 1.0f),
        ImVec4(0.337f, 0.675f, 0.302f, 1.0f),
        ImVec4(0.180f, 0.173f, 0.608f, 1.0f),
        ImVec4(0.929f, 0.945f, 0.443f, 1.0f),
        ImVec4(0.557f, 0.314f, 0.161f, 1.0f),
        ImVec4(0.333f, 0.220f, 0.000f, 1.0f),
        ImVec4(0.769f, 0.424f, 0.443f, 1.0f),
        ImVec4(0.290f, 0.290f, 0.290f, 1.0f),
        ImVec4(0.482f, 0.482f, 0.482f, 1.0f),
        ImVec4(0.663f, 1.000f, 0.624f, 1.0f),
        ImVec4(0.439f, 0.427f, 0.922f, 1.0f),
        ImVec4(0.698f, 0.698f, 0.698f, 1.0f)
    };

    color &= 0x0F;

    ImGui::ColorButton("##C64Color", palette[color], ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(16.0f, 16.0f));

    ImGui::SameLine();

    ImGui::Text("$%02X - %s", static_cast<unsigned>(color), colorNames[color]);
}

void EmulatorUI::drawSIDRegisters(const MediaViewState& v)
{
    const auto& sids = v.debugger.sids;

    if (sids.empty())
    {
        ImGui::TextUnformatted("No SID chips available.");
        return;
    }

    ImGui::Text("Installed SID Chips: %u", static_cast<unsigned>(sids.size()));

    ImGui::Separator();

    if (ImGui::BeginTabBar("SIDChipTabs"))
    {
        for (const auto& sid : sids)
        {
            char label[64];

            std::snprintf(label, sizeof(label), "SID %u ($%04X)###SID%u", static_cast<unsigned>(sid.id),
                           static_cast<unsigned>(sid.baseAddress), static_cast<unsigned>(sid.id));

            if (ImGui::BeginTabItem(label))
            {
                ImGui::PushID(static_cast<int>(sid.id));

                if (ImGui::BeginTabBar("SIDInspectorTabs"))
                {
                    if (ImGui::BeginTabItem("Overview"))
                    {
                        drawSIDOverview(sid);
                        ImGui::EndTabItem();
                    }

                    if (ImGui::BeginTabItem("Voices"))
                    {
                        drawSIDVoices(sid);
                        ImGui::EndTabItem();
                    }

                    if (ImGui::BeginTabItem("Filter"))
                    {
                        drawSIDFilter(sid);
                        ImGui::EndTabItem();
                    }

                    if (ImGui::BeginTabItem("Raw Registers"))
                    {
                        drawSIDRawRegisters(sid);
                        ImGui::EndTabItem();
                    }

                    ImGui::EndTabBar();
                }

                ImGui::PopID();

                ImGui::EndTabItem();
            }
        }

        ImGui::EndTabBar();
    }
}

void EmulatorUI::drawSIDOverview(const SIDRegisterView& sid)
{
    ImGui::TextUnformatted("SID Configuration");

    ImGui::Separator();

    ImGui::Text("Model: MOS %s", sid.sid8580 ? "8580" : "6581");

    ImGui::Text("SID ID: %u", static_cast<unsigned>(sid.id));
    ImGui::Text("Base Address: $%04X", static_cast<unsigned>(sid.baseAddress));

    ImGui::Text("Enabled: %s", sid.enabled ? "Yes" : "No");
    ImGui::Text("Muted: %s", sid.muted ? "Yes" : "No");

    ImGui::Separator();

    ImGui::TextUnformatted("Audio Configuration");

    ImGui::Text("Mixer Volume: %u%%", static_cast<unsigned>(sid.volume));
    ImGui::Text("Panning: %d", static_cast<int>(sid.panning));
    ImGui::Text("Master Volume: %u / 15", static_cast<unsigned>(sid.registers[0x18] & 0x0F));

    ImGui::Separator();

    ImGui::TextUnformatted("Readable Registers");

    ImGui::Text("POT X: $%02X", static_cast<unsigned>(sid.registers[0x19]));
    ImGui::Text("POT Y: $%02X", static_cast<unsigned>(sid.registers[0x1A]));
    ImGui::Text("OSC 3: $%02X", static_cast<unsigned>(sid.registers[0x1B]));
    ImGui::Text("ENV 3: $%02X", static_cast<unsigned>(sid.registers[0x1C]));
}

void EmulatorUI::drawSIDVoices(const SIDRegisterView& sid)
{
    const auto& regs = sid.registers;

    ImGui::TextUnformatted("SID Voice Configuration");

    ImGui::Separator();

    for (int i = 0; i < 3; ++i)
    {
        ImGui::PushID(i);

        char label[32];

        std::snprintf(label, sizeof(label), "Voice %d", i + 1);

        if (ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen))
        {
            const size_t offset = i * 7;

            const uint16_t frequency = static_cast<uint16_t>(regs[offset]) |(static_cast<uint16_t>(regs[offset + 1]) << 8);
            const uint16_t pulseWidth = static_cast<uint16_t>(regs[offset + 2]) | (static_cast<uint16_t>(regs[offset + 3] & 0x0F) << 8);

            const uint8_t control = regs[offset + 4];

            const uint8_t attackDecay = regs[offset + 5];
            const uint8_t sustainRelease = regs[offset + 6];

            const uint8_t attack = (attackDecay >> 4) & 0x0F;
            const uint8_t decay = attackDecay & 0x0F;

            const uint8_t sustain = (sustainRelease >> 4) & 0x0F;
            const uint8_t release = sustainRelease & 0x0F;

            // Oscillator configuration
            ImGui::TextUnformatted("Oscillator");

            ImGui::Text("Frequency Register: $%04X (%u)", static_cast<unsigned>(frequency), static_cast<unsigned>(frequency));

            ImGui::Text("Pulse Width: $%03X (%u)", static_cast<unsigned>(pulseWidth), static_cast<unsigned>(pulseWidth));

            ImGui::Text("Pulse Duty Cycle: %.1f%%", (pulseWidth / 4096.0) * 100.0);

            ImGui::Separator();

            // Waveform selection
            ImGui::TextUnformatted("Waveforms");

            ImGui::Text("Triangle: %s", (control & 0x10) ? "On" : "Off");
            ImGui::Text("Sawtooth: %s", (control & 0x20) ? "On" : "Off");
            ImGui::Text("Pulse: %s", (control & 0x40) ? "On" : "Off");
            ImGui::Text("Noise: %s", (control & 0x80) ? "On" : "Off");

            ImGui::Separator();

            // Control register flags
            ImGui::TextUnformatted("Control Flags");

            ImGui::Text("Gate: %s", (control & 0x01) ? "On" : "Off");
            ImGui::Text("Sync: %s", (control & 0x02) ? "On" : "Off");
            ImGui::Text("Ring Modulation: %s", (control & 0x04) ? "On" : "Off");
            ImGui::Text("Test: %s", (control & 0x08) ? "On" : "Off");

            ImGui::Separator();

            // Envelope configuration
            ImGui::TextUnformatted("ADSR Envelope");

            ImGui::Text("Attack:  %u", static_cast<unsigned>(attack));
            ImGui::Text("Decay:   %u", static_cast<unsigned>(decay));
            ImGui::Text("Sustain: %u", static_cast<unsigned>(sustain));
            ImGui::Text("Release: %u", static_cast<unsigned>(release));

            ImGui::Spacing();
        }

        ImGui::PopID();
    }
}

void EmulatorUI::drawSIDFilter(const SIDRegisterView& sid)
{
    const auto& regs = sid.registers;

    // Decode filter registers
    const uint16_t cutoff = static_cast<uint16_t>(regs[0x15] & 0x07) | (static_cast<uint16_t>(regs[0x16]) << 3);

    const uint8_t resonance = (regs[0x17] >> 4) & 0x0F;
    const uint8_t routing = regs[0x17] & 0x0F;

    const uint8_t mode = regs[0x18];
    const uint8_t volume = mode & 0x0F;

    ImGui::TextUnformatted("SID Filter Configuration");

    ImGui::Separator();

    // Filter parameters
    ImGui::TextUnformatted("Filter Parameters");

    ImGui::Text("Cutoff: $%03X (%u / 2047)", static_cast<unsigned>(cutoff), static_cast<unsigned>(cutoff));

    ImGui::ProgressBar(cutoff / 2047.0f, ImVec2(-1.0f, 0.0f));

    ImGui::Text("Resonance: %u / 15", static_cast<unsigned>(resonance));
    ImGui::ProgressBar(resonance / 15.0f, ImVec2(-1.0f, 0.0f));

    ImGui::Separator();

    // Filter routing
    ImGui::TextUnformatted("Filter Routing");

    ImGui::Text("Voice 1: %s", (routing & 0x01) ? "Filtered" : "Direct");
    ImGui::Text("Voice 2: %s", (routing & 0x02) ? "Filtered" : "Direct");
    ImGui::Text("Voice 3: %s", (routing & 0x04) ? "Filtered" : "Direct");
    ImGui::Text("External Input: %s", (routing & 0x08) ? "Filtered" : "Direct");

    ImGui::Separator();

    // Filter modes
    ImGui::TextUnformatted("Filter Modes");

    ImGui::Text("Low Pass: %s", (mode & 0x10) ? "On" : "Off");
    ImGui::Text("Band Pass: %s", (mode & 0x20) ? "On" : "Off");
    ImGui::Text("High Pass: %s", (mode & 0x40) ? "On" : "Off");
    ImGui::Text("Voice 3 Direct Output Disabled: %s", (mode & 0x80) ? "Yes" : "No");

    ImGui::Separator();

    // Master volume
    ImGui::TextUnformatted("Master Volume");

    ImGui::Text("Volume: %u / 15", static_cast<unsigned>(volume));

    ImGui::ProgressBar(volume / 15.0f, ImVec2(-1.0f, 0.0f));
}

void EmulatorUI::drawSIDRawRegisters(const SIDRegisterView& sid)
{
    const auto& regs = sid.registers;

    static constexpr const char* registerNames[] =
    {
        "Voice 1 Frequency Low",      // $00
        "Voice 1 Frequency High",     // $01
        "Voice 1 Pulse Width Low",    // $02
        "Voice 1 Pulse Width High",   // $03
        "Voice 1 Control",            // $04
        "Voice 1 Attack / Decay",     // $05
        "Voice 1 Sustain / Release",  // $06

        "Voice 2 Frequency Low",      // $07
        "Voice 2 Frequency High",     // $08
        "Voice 2 Pulse Width Low",    // $09
        "Voice 2 Pulse Width High",   // $0A
        "Voice 2 Control",            // $0B
        "Voice 2 Attack / Decay",     // $0C
        "Voice 2 Sustain / Release",  // $0D

        "Voice 3 Frequency Low",      // $0E
        "Voice 3 Frequency High",     // $0F
        "Voice 3 Pulse Width Low",    // $10
        "Voice 3 Pulse Width High",   // $11
        "Voice 3 Control",            // $12
        "Voice 3 Attack / Decay",     // $13
        "Voice 3 Sustain / Release",  // $14

        "Filter Cutoff Low",          // $15
        "Filter Cutoff High",         // $16
        "Filter Resonance / Routing", // $17
        "Filter Mode / Volume",       // $18

        "Potentiometer X",            // $19
        "Potentiometer Y",            // $1A
        "Voice 3 Oscillator Output",  // $1B
        "Voice 3 Envelope Output"     // $1C
    };

    static_assert(sizeof(registerNames) / sizeof(registerNames[0]) == 0x1D, "Incorrect SID register description count"
    );

    ImGui::Text("SID Registers ($%04X-$%04X)", static_cast<unsigned>(sid.baseAddress), static_cast<unsigned>(sid.baseAddress + 0x1C));

    ImGui::TextUnformatted("Write-only registers display internal stored values.");

    ImGui::Separator();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("SIDRawRegisterTable", 6, flags, ImVec2(0.0f, 0.0f)))
    {
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 65.0f);
        ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthFixed, 45.0f);
        ImGui::TableSetupColumn("Decimal", ImGuiTableColumnFlags_WidthFixed, 65.0f);
        ImGui::TableSetupColumn("Binary", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Access", ImGuiTableColumnFlags_WidthFixed, 75.0f);
        ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthFixed, 220.0f);

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < 0x1D; ++i)
        {
            const uint8_t value = regs[i];

            char binary[9];

            for (int bit = 0; bit < 8; ++bit)
                binary[bit] = ((value >> (7 - bit)) & 1) ? '1' : '0';

            binary[8] = '\0';

            ImGui::TableNextRow();

            // Register address
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("$%04X", static_cast<unsigned>(sid.baseAddress + i));

            // Hexadecimal value
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("$%02X", static_cast<unsigned>(value));

            // Decimal value
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", static_cast<unsigned>(value));

            // Binary value
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(binary);

            // Hardware access type
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(i < 0x19 ? "Write Only" : "Read Only");

            // Register description
            ImGui::TableSetColumnIndex(5);
            ImGui::TextUnformatted(registerNames[i]);
        }

        ImGui::EndTable();
    }
}

void EmulatorUI::drawCIARegisters(const CIARegisterView& cia)
{
    if (!cia.available)
    {
        ImGui::TextUnformatted("CIA state unavailable.");
        return;
    }

    ImGui::PushID(static_cast<int>(cia.id));

    ImGui::Text("MOS 6526 - CIA %u", static_cast<unsigned>(cia.id));
    ImGui::Text("Base Address: $%04X", static_cast<unsigned>(cia.baseAddress));

    ImGui::Separator();

    if (ImGui::BeginTabBar("CIAInspectorTabs"))
    {
        if (ImGui::BeginTabItem("Overview"))
        {
            drawCIAOverview(cia);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Timers"))
        {
            drawCIATimers(cia);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("TOD"))
        {
            drawCIATOD(cia);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Raw Registers"))
        {
            drawCIARawRegisters(cia);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::PopID();
}

void EmulatorUI::drawCIAOverview(const CIARegisterView& cia)
{
    const auto& regs = cia.registers;

    ImGui::TextUnformatted("Data Ports");

    ImGui::Text("Port A Latch: $%02X", static_cast<unsigned>(regs[0x00]));
    ImGui::Text("Port B Latch: $%02X", static_cast<unsigned>(regs[0x01]));
    ImGui::Text("Data Direction A: $%02X", static_cast<unsigned>(regs[0x02]));
    ImGui::Text("Data Direction B: $%02X", static_cast<unsigned>(regs[0x03]));

    ImGui::Separator();

    ImGui::TextUnformatted("Interrupt Configuration");

    ImGui::Text("Interrupt Status: $%02X", static_cast<unsigned>(cia.irqStatus));
    ImGui::Text("Interrupt Mask: $%02X", static_cast<unsigned>(cia.irqMask));

    ImGui::Text("%s Asserted: %s", cia.id == 1 ? "IRQ" : "NMI Output", cia.irqAsserted ? "Yes" : "No");

    ImGui::Separator();

    ImGui::TextUnformatted("Serial Interface");

    ImGui::Text("Serial Data Register: $%02X", static_cast<unsigned>(regs[0x0C]));
    ImGui::Text("Shift Register: $%02X", static_cast<unsigned>(cia.shiftRegister));
    ImGui::Text("Shift Count: %u", static_cast<unsigned>(cia.shiftCount));

    ImGui::Text("CNT Line: %s", cia.cntLevel ? "High" : "Low");
    ImGui::Text("SP Line: %s", cia.spLevel ? "High" : "Low");

    ImGui::Text("Serial Direction: %s", (regs[0x0E] & 0x40) ? "Output" : "Input");

    ImGui::Separator();

    ImGui::TextUnformatted("Control Registers");

    ImGui::Text("Control Register A: $%02X", static_cast<unsigned>(regs[0x0E]));
    ImGui::Text("Control Register B: $%02X", static_cast<unsigned>(regs[0x0F]));
}

void EmulatorUI::drawCIATimers(const CIARegisterView& cia)
{
    const auto& regs = cia.registers;

    const uint16_t timerA = static_cast<uint16_t>(regs[0x04]) | (static_cast<uint16_t>(regs[0x05]) << 8);
    const uint16_t timerB = static_cast<uint16_t>(regs[0x06]) | (static_cast<uint16_t>(regs[0x07]) << 8);

    const uint8_t cra = regs[0x0E];
    const uint8_t crb = regs[0x0F];

    static constexpr const char* timerBClockSources[] =
    {
        "System Clock (PHI2)",
        "CNT Rising Edge",
        "Timer A Underflow",
        "Timer A Underflow while CNT High"
    };

    ImGui::TextUnformatted("CIA Timer Configuration");

    ImGui::Separator();

    // Display both timers using shared rendering logic
    for (int i = 0; i < 2; ++i)
    {
        ImGui::PushID(i);

        const bool isTimerA = (i == 0);

        const uint16_t counter = isTimerA ? timerA : timerB;
        const uint16_t latch = isTimerA ? cia.timerALatch : cia.timerBLatch;
        const uint8_t control = isTimerA ? cra : crb;
        const uint8_t irqBit = isTimerA ? 0x01 : 0x02;

        const bool running = (control & 0x01) != 0;
        const bool portOutput = (control & 0x02) != 0;
        const bool toggleMode = (control & 0x04) != 0;
        const bool oneShot = (control & 0x08) != 0;

        if (ImGui::CollapsingHeader(isTimerA ? "Timer A" : "Timer B", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::TextColored(running ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Status: %s",
                running ? "Running" : "Stopped");

            ImGui::Separator();

            // Timer values
            ImGui::Text("Counter: $%04X (%u)", static_cast<unsigned>(counter), static_cast<unsigned>(counter));
            ImGui::Text("Reload Latch: $%04X (%u)", static_cast<unsigned>(latch), static_cast<unsigned>(latch));

            // Remaining counter relative to full 16-bit range
            ImGui::ProgressBar(counter / 65535.0f, ImVec2(-1.0f, 0.0f), "16-bit Counter");

            ImGui::Separator();

            // Timer operating mode
            ImGui::Text("Control Register: $%02X", static_cast<unsigned>(control));
            ImGui::Text("Operating Mode: %s", oneShot ? "One-Shot" : "Continuous");

            // Timer clock source
            if (isTimerA)
                ImGui::Text("Clock Source: %s", (control & 0x20) ? "CNT Rising Edge" : "System Clock (PHI2)");
            else
            {
                const uint8_t source = (control >> 5) & 0x03;
                ImGui::Text("Clock Source: %s", timerBClockSources[source]);
            }

            ImGui::Separator();

            // Timer port output configuration
            ImGui::Text("%s Output: %s", isTimerA ? "PB6" : "PB7", portOutput ? "Enabled" : "Disabled");
            ImGui::Text("Output Mode: %s", toggleMode ? "Toggle" : "Pulse");

            ImGui::Separator();

            // Interrupt information
            const bool pending = (cia.irqStatus & irqBit) != 0;
            const bool enabled = (cia.irqMask & irqBit) != 0;

            ImGui::Text("Interrupt Enabled: %s", enabled ? "Yes" : "No");

            ImGui::TextColored(pending ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Interrupt Pending: %s",
                pending ? "Yes" : "No");

            ImGui::Spacing();
        }

        ImGui::PopID();
    }
}

void EmulatorUI::drawCIATOD(const CIARegisterView& cia)
{
    const auto& regs = cia.registers;

    // Shared time rendering helper.
    // Internal TOD values are stored in binary, not BCD.
    const auto drawTime = [](const char* label, const std::array<uint8_t, 4>& time)
    {
        const unsigned hour24 = time[3];
        const unsigned hour12 = (hour24 % 12 == 0) ? 12 : hour24 % 12;

        ImGui::TextUnformatted(label);

        ImGui::Text("%02u:%02u:%02u.%u %s",
                    hour12,
                    static_cast<unsigned>(time[2]),
                    static_cast<unsigned>(time[1]),
                    static_cast<unsigned>(time[0]),
                    hour24 >= 12 ? "PM" : "AM");
    };

    ImGui::TextUnformatted("Time-of-Day Clock");

    ImGui::Separator();

    // Live clock
    drawTime("Current Time", cia.todClock);

    ImGui::TextColored(cia.todStopped ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Clock Status: %s",
        cia.todStopped ? "Stopped" : "Running");

    ImGui::Separator();

    // Alarm configuration
    drawTime("Alarm Time", cia.todAlarm);

    const bool alarmEnabled = (cia.irqMask & 0x04) != 0;
    const bool alarmPending = (cia.irqStatus & 0x04) != 0;

    ImGui::Text("Alarm Interrupt Enabled: %s", alarmEnabled ? "Yes" : "No");
    ImGui::TextColored(alarmPending ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Alarm Interrupt Pending: %s",
        alarmPending ? "Yes" : "No");

    ImGui::Separator();

    // TOD configuration
    ImGui::TextUnformatted("Clock Configuration");

    ImGui::Text("TOD Input Frequency: %s", (regs[0x0E] & 0x80) ? "50 Hz" : "60 Hz");
    ImGui::Text("TOD Write Target: %s", cia.todAlarmSetMode ? "Alarm" : "Clock");
    ImGui::Text("TOD Read Latch: %s", cia.todLatched ? "Active" : "Inactive");

    ImGui::Separator();

    // Hardware-visible register values
    ImGui::TextUnformatted("TOD Register Values (BCD)");

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable;

    if (ImGui::BeginTable("CIATODRegisters", 3, flags))
    {
        ImGui::TableSetupColumn("Address");
        ImGui::TableSetupColumn("Register");
        ImGui::TableSetupColumn("Value");

        ImGui::TableHeadersRow();

        static constexpr const char* names[] =
        {
            "Tenths of Second",
            "Seconds",
            "Minutes",
            "Hours / AM-PM"
        };

        for (int i = 0; i < 4; ++i)
        {
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);

            ImGui::Text("$%04X", static_cast<unsigned>(cia.baseAddress + 0x08 + i));

            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(names[i]);

            ImGui::TableSetColumnIndex(2);

            ImGui::Text("$%02X", static_cast<unsigned>(regs[0x08 + i]));
        }

        ImGui::EndTable();
    }
}

void EmulatorUI::drawCIARawRegisters(const CIARegisterView& cia)
{
    const auto& regs = cia.registers;

    static constexpr const char* registerNames[] =
    {
        "Port A Output Latch",       // $00
        "Port B Output Latch",       // $01
        "Data Direction Register A", // $02
        "Data Direction Register B", // $03
        "Timer A Low Byte",          // $04
        "Timer A High Byte",         // $05
        "Timer B Low Byte",          // $06
        "Timer B High Byte",         // $07
        "TOD Tenths of Second",      // $08
        "TOD Seconds",               // $09
        "TOD Minutes",               // $0A
        "TOD Hours / AM-PM",         // $0B
        "Serial Data Register",      // $0C
        "Interrupt Control Register",// $0D
        "Control Register A",        // $0E
        "Control Register B"         // $0F
    };

    static_assert(sizeof(registerNames) / sizeof(registerNames[0]) == 0x10, "Incorrect CIA register description count"
    );

    ImGui::Text("CIA Registers ($%04X-$%04X)", static_cast<unsigned>(cia.baseAddress), static_cast<unsigned>(cia.baseAddress + 0x0F));

    ImGui::TextWrapped("Port values represent internal output latches. " "Register inspection does not acknowledge interrupts.");

    ImGui::Separator();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("CIARawRegisterTable", 5, flags))
    {
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 65.0f);
        ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthFixed, 45.0f);
        ImGui::TableSetupColumn("Decimal", ImGuiTableColumnFlags_WidthFixed, 65.0f);

        ImGui::TableSetupColumn("Binary", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthFixed, 220.0f);

        ImGui::TableHeadersRow();

        for (size_t i = 0; i < regs.size(); ++i)
        {
            const uint8_t value = regs[i];

            char binary[9];

            for (int bit = 0; bit < 8; ++bit)
                binary[bit] = ((value >> (7 - bit)) & 1) ? '1' : '0';

            binary[8] = '\0';

            ImGui::TableNextRow();

            // Register address
            ImGui::TableSetColumnIndex(0);

            ImGui::Text("$%04X", static_cast<unsigned>(cia.baseAddress + i));

            // Hexadecimal value
            ImGui::TableSetColumnIndex(1);

            ImGui::Text("$%02X", static_cast<unsigned>(value));

            // Decimal value
            ImGui::TableSetColumnIndex(2);

            ImGui::Text("%u", static_cast<unsigned>(value));

            // Binary value
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(binary);

            // Register description
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(registerNames[i]);
        }

        ImGui::EndTable();
    }

    ImGui::Separator();

    // Additional internal registers
    ImGui::TextUnformatted("Internal Register State");

    ImGui::Text("Timer A Reload Latch: $%04X", static_cast<unsigned>(cia.timerALatch));
    ImGui::Text("Timer B Reload Latch: $%04X", static_cast<unsigned>(cia.timerBLatch));
    ImGui::Text("Interrupt Mask: $%02X", static_cast<unsigned>(cia.irqMask));
    ImGui::Text("Interrupt Flags: $%02X", static_cast<unsigned>(cia.irqStatus));
    ImGui::Text("Serial Shift Register: $%02X", static_cast<unsigned>(cia.shiftRegister));
    ImGui::Text("Serial Shift Count: %u", static_cast<unsigned>(cia.shiftCount));
}

void EmulatorUI::drawCIA1Registers(const MediaViewState& v)
{
    drawCIARegisters(v.debugger.cia1);
}

void EmulatorUI::drawCIA2Registers(const MediaViewState& v)
{
    drawCIARegisters(v.debugger.cia2);
}

void EmulatorUI::drawREURegisters(const MediaViewState& v)
{
    const auto& reu = v.debugger.reu;

    if (!reu.available)
    {
        ImGui::TextUnformatted("REU state unavailable.");
        return;
    }

    if (!reu.enabled)
    {
        ImGui::TextUnformatted("RAM Expansion Unit is disabled.");
        return;
    }

    if (ImGui::BeginTabBar("REUInspectorTabs"))
    {
        if (ImGui::BeginTabItem("Overview"))
        {
            drawREUOverview(reu);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("DMA"))
        {
            drawREUDMA(reu);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Raw Registers"))
        {
            drawREURawRegisters(reu);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void EmulatorUI::drawREUDMA(const REURegisterView& reu)
{
    static constexpr const char* dmaPhases[] =
    {
        "Idle",
        "Requested",
        "Transfer",
        "Swap Write",
        "Verify Extra Cycle"
    };

    static constexpr const char* transferTypes[] =
    {
        "C64 to REU",
        "REU to C64",
        "Swap",
        "Verify"
    };

    ImGui::TextUnformatted("REU DMA Engine");

    ImGui::Separator();

    // DMA status
    ImGui::TextColored(reu.dmaInProgress ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "DMA Status: %s",
        reu.dmaInProgress ? "Active" : "Inactive");

    ImGui::Text("DMA Requested: %s", reu.dmaRequested ? "Yes" : "No");
    ImGui::Text("Owns DMA Bus: %s", reu.ownsDMABus ? "Yes" : "No");

    ImGui::Text("DMA Phase: %s", reu.dmaPhase < 5 ? dmaPhases[reu.dmaPhase] : "Unknown");

    ImGui::Text("DMA Transfer Type: %s", transferTypes[reu.transferType & 0x03]);

    ImGui::Text("Bytes Remaining: %u", static_cast<unsigned>(reu.remaining));

    ImGui::Separator();

    // Live registers
    ImGui::TextUnformatted("Live Transfer Registers");

    ImGui::Text("C64 Address: $%04X", static_cast<unsigned>(reu.c64Address));
    ImGui::Text("REU Address: $%06X", static_cast<unsigned>(reu.reuAddress));
    ImGui::Text("Transfer Length: $%04X", static_cast<unsigned>(reu.transferLength));

    ImGui::Separator();

    // Shadow registers
    ImGui::TextUnformatted("Shadow Registers");

    ImGui::Text("C64 Address: $%04X", static_cast<unsigned>(reu.shadowC64Address));
    ImGui::Text("REU Address: $%06X", static_cast<unsigned>(reu.shadowREUAddress));
    ImGui::Text("Transfer Length: $%04X", static_cast<unsigned>(reu.shadowTransferLength));

    ImGui::Text("Autoload: %s", (reu.registers[0x01] & 0x20) ? "Enabled" : "Disabled");

    ImGui::Separator();

    // Internal transfer status
    ImGui::TextUnformatted("Internal Transfer Status");

    ImGui::TextColored(reu.verifyFailed ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Verify Failed: %s",
        reu.verifyFailed ? "Yes" : "No");

    ImGui::Text("End of Block: %s", reu.endOfBlock ? "Yes" : "No");
}

void EmulatorUI::drawREURawRegisters(const REURegisterView& reu)
{
    const auto& regs = reu.registers;

    static constexpr const char* registerNames[] =
    {
        "Status Register",          // $DF00
        "Command Register",         // $DF01
        "C64 Address Low",          // $DF02
        "C64 Address High",         // $DF03
        "REU Address Low",          // $DF04
        "REU Address High",         // $DF05
        "REU Bank Register",        // $DF06
        "Transfer Length Low",      // $DF07
        "Transfer Length High",     // $DF08
        "Interrupt Mask Register",  // $DF09
        "Address Control Register"  // $DF0A
    };

    static_assert(sizeof(registerNames) / sizeof(registerNames[0]) == 0x0B, "Incorrect REU register description count"
    );

    ImGui::TextUnformatted("REU Registers ($DF00-$DF0A)");

    ImGui::TextWrapped("Register inspection does not acknowledge interrupts " "or clear transfer status flags.");

    ImGui::Separator();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("REURawRegisterTable", 5, flags))
    {
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 65.0f);
        ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthFixed, 45.0f);
        ImGui::TableSetupColumn("Decimal", ImGuiTableColumnFlags_WidthFixed, 65.0f);
        ImGui::TableSetupColumn("Binary", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthFixed, 220.0f);

        ImGui::TableHeadersRow();

        for (size_t i = 0; i < regs.size(); ++i)
        {
            const uint8_t value = regs[i];

            char binary[9];

            for (int bit = 0; bit < 8; ++bit)
                binary[bit] = ((value >> (7 - bit)) & 1) ? '1' : '0';


            binary[8] = '\0';

            ImGui::TableNextRow();

            // Address
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("$%04X", static_cast<unsigned>(0xDF00 + i));

            // Hexadecimal
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("$%02X", static_cast<unsigned>(value));

            // Decimal
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", static_cast<unsigned>(value));

            // Binary
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(binary);

            // Description
            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(registerNames[i]);
        }

        ImGui::EndTable();
    }
}

void EmulatorUI::drawREUOverview(const REURegisterView& reu)
{
    const auto& regs = reu.registers;

    const uint8_t status = regs[0x00];
    const uint8_t command = regs[0x01];
    const uint8_t irqMask = regs[0x09];
    const uint8_t addressControl = regs[0x0A];

    static constexpr const char* transferTypes[] =
    {
        "C64 to REU",
        "REU to C64",
        "Swap",
        "Verify"
    };

    ImGui::TextUnformatted("RAM Expansion Unit");

    ImGui::Separator();

    // Hardware configuration
    ImGui::TextUnformatted("Hardware Configuration");

    ImGui::Text("Model: %s", displayNameForREUModel(reu.model).data());

    ImGui::Text("Installed RAM: %u KB", static_cast<unsigned>(reu.ramSize / 1024));

    if (reu.ramSize > 0)
        ImGui::Text("RAM Range: $000000-$%06X", static_cast<unsigned>(reu.ramSize - 1));

    ImGui::Separator();

    // Transfer configuration
    ImGui::TextUnformatted("Transfer Configuration");

    ImGui::Text("C64 Address: $%04X", static_cast<unsigned>(reu.c64Address));
    ImGui::Text("REU Address: $%06X", static_cast<unsigned>(reu.reuAddress));
    ImGui::Text("Length Register: $%04X", static_cast<unsigned>(reu.transferLength));

    ImGui::Text("Decoded Transfer Length: %u bytes", static_cast<unsigned>(reu.transferLengthBytes));

    ImGui::Text("Transfer Type: %s", transferTypes[command & 0x03]);
    ImGui::Text("Trigger Mode: %s", (command & 0x10) ? "Immediate" : "$FF00 Write");
    ImGui::Text("Autoload: %s", (command & 0x20) ? "Enabled" : "Disabled");
    ImGui::Text("Execute Bit: %s", (command & 0x80) ? "Set" : "Clear");

    ImGui::Separator();

    // Address control
    ImGui::TextUnformatted("Address Control");

    ImGui::Text("C64 Address: %s", (addressControl & 0x80) ? "Fixed" : "Increment");
    ImGui::Text("REU Address: %s", (addressControl & 0x40) ? "Fixed" : "Increment");

    ImGui::Separator();

    // Status register
    ImGui::TextUnformatted("Status");

    ImGui::Text("Status Register: $%02X", static_cast<unsigned>(status));

    ImGui::Text("Verify Error: %s", (status & 0x20) ? "Yes" : "No");
    ImGui::Text("End of Block: %s", (status & 0x40) ? "Yes" : "No");
    ImGui::Text("IRQ Pending: %s", (status & 0x80) ? "Yes" : "No");

    ImGui::Separator();

    // Interrupt configuration
    ImGui::TextUnformatted("Interrupt Configuration");

    ImGui::Text("Global IRQ Enable: %s", (irqMask & 0x80) ? "Yes" : "No");
    ImGui::Text("End of Block IRQ: %s", (irqMask & 0x40) ? "Enabled" : "Disabled");
    ImGui::Text("Verify Error IRQ: %s", (irqMask & 0x20) ? "Enabled" : "Disabled");
}

void EmulatorUI::drawPLARegisters(const MediaViewState& v)
{
    const auto& pla = v.debugger.pla;

    if (!pla.available)
    {
        ImGui::TextUnformatted("PLA state unavailable.");
        return;
    }

    ImGui::TextUnformatted("Programmable Logic Array");

    ImGui::Separator();

    if (ImGui::BeginTabBar("PLAInspectorTabs"))
    {
        if (ImGui::BeginTabItem("Overview"))
        {
            drawPLAOverview(pla);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Memory Map"))
        {
            drawPLAMemoryMap(pla);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
}

void EmulatorUI::drawPLAOverview(const PLARegisterView& pla)
{
    // CPU port configuration
    ImGui::TextUnformatted("6510 CPU Port");

    if (pla.cpuPortAvailable)
    {
        ImGui::Text("Data Direction ($0000): $%02X", static_cast<unsigned>(pla.cpuDDR));
        ImGui::Text("CPU Port ($0001): $%02X", static_cast<unsigned>(pla.cpuPort));
        ImGui::Text("Effective Port: $%02X", static_cast<unsigned>(pla.effectivePort));
    }
    else
        ImGui::TextUnformatted("CPU port unavailable.");

    ImGui::Separator();

    // PLA configuration
    ImGui::TextUnformatted("Memory Control");

    ImGui::Text("Memory Control Register: $%02X", static_cast<unsigned>(pla.memoryControl));
    ImGui::Text("PLA Mode Index: %u / 31", static_cast<unsigned>(pla.modeIndex));

    ImGui::Text("LORAM:  %d", pla.loram ? 1 : 0);
    ImGui::Text("HIRAM:  %d", pla.hiram ? 1 : 0);
    ImGui::Text("CHAREN: %d", pla.charen ? 1 : 0);

    ImGui::Separator();

    // Cartridge configuration
    ImGui::TextUnformatted("Cartridge Configuration");

    ImGui::Text("Cartridge Attached: %s", pla.cartridgeAttached ? "Yes" : "No");
    ImGui::Text("GAME: %s", pla.game ? "High (Inactive)" : "Low (Asserted)");
    ImGui::Text("EXROM: %s", pla.exrom ? "High (Inactive)" : "Low (Asserted)");

    const char* cartridgeMode = "None";

    if (pla.game && !pla.exrom)
        cartridgeMode = "8 KB";
    else if (!pla.game && !pla.exrom)
        cartridgeMode = "16 KB";
    else if (!pla.game && pla.exrom)
        cartridgeMode = "Ultimax";

    ImGui::Text("Cartridge Mapping Mode: %s", cartridgeMode);
    ImGui::Text("Game Killer Override: %s", pla.gameKillerOverride ? "Active" : "Inactive");

    ImGui::Separator();

    // Memory visibility
    ImGui::TextUnformatted("Memory Visibility");

    ImGui::Text("$8000-$9FFF: %s", pla.banks[0x08]);
    ImGui::Text("$A000-$BFFF: %s", pla.banks[0x0A]);
    ImGui::Text("$C000-$CFFF: %s", pla.banks[0x0C]);
    ImGui::Text("$D000-$DFFF: %s", pla.banks[0x0D]);
    ImGui::Text("$E000-$FFFF: %s", pla.banks[0x0E]);
}

void EmulatorUI::drawPLAMemoryMap(const PLARegisterView& pla)
{
    ImGui::TextUnformatted("CPU Memory Map");

    ImGui::TextWrapped("Current PLA bank selection for each 4 KB region.");

    ImGui::Separator();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable;

    if (ImGui::BeginTable("PLAMemoryMap", 4, flags))
    {
        ImGui::TableSetupColumn("Start");
        ImGui::TableSetupColumn("End");
        ImGui::TableSetupColumn("Size");
        ImGui::TableSetupColumn("Mapped Bank");

        ImGui::TableHeadersRow();

        for (size_t i = 0; i < pla.banks.size(); ++i)
        {
            const uint16_t start = static_cast<uint16_t>(i << 12);
            const uint16_t end = static_cast<uint16_t>(start | 0x0FFF);

            const char* bank = pla.banks[i] ? pla.banks[i] : "Unknown";

            ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);

            // RAM - Green
            if (std::strcmp(bank, "RAM") == 0)
                color = ImVec4(0.4f, 1.0f, 0.4f, 1.0f);

            // I/O - Yellow
            else if (std::strcmp(bank, "I/O") == 0)
                color = ImVec4(1.0f, 0.8f, 0.3f, 1.0f);

            // Unmapped - Red
            else if (std::strcmp(bank, "Unmapped") == 0)
                color = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);

            // Cartridge - Purple
            else if (std::strncmp(bank, "Cartridge", 9) == 0)
                color = ImVec4(0.8f, 0.5f, 1.0f, 1.0f);

            // ROM - Blue
            else if (std::strstr(bank, "ROM"))
                color = ImVec4(0.4f, 0.7f, 1.0f, 1.0f);

            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::Text("$%04X", static_cast<unsigned>(start));

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("$%04X", static_cast<unsigned>(end));

            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted("4 KB");

            ImGui::TableSetColumnIndex(3);
            ImGui::TextColored(color, "%s", bank);
        }

        ImGui::EndTable();
    }

    ImGui::Separator();

    ImGui::TextWrapped("This map shows PLA bank selection, not individual " "device registers or write destinations beneath ROM.");

    ImGui::TextWrapped("$0000 and $0001 are handled separately " "by the 6510 CPU port.");
}
