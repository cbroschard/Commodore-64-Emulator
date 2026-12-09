// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef VIDEOMODE_H_INCLUDED
#define VIDEOMODE_H_INCLUDED

#include <cstdint>

static constexpr uint8_t SPRITE_STEAL_POINTER = 1u << 1;
static constexpr uint8_t SPRITE_STEAL_DATA0   = 1u << 2;
static constexpr uint8_t SPRITE_STEAL_DATA1   = 1u << 3;
static constexpr uint8_t SPRITE_STEAL_DATA2   = 1u << 4;

enum class VideoMode { NTSC, PAL};

enum class VicBusPhase : uint8_t
{
    Phi1,
    Phi2
};

struct ModeConfig
{
    uint16_t maxRasterLines;
    uint8_t  cyclesPerLine;
    uint8_t  frameRate;
    uint16_t vblankStartLine;
    uint16_t vblankEndLine;
    int      visibleLines;
    int      badLineCycles;
    int      firstVisibleLine;
    int      lastVisibleLine;
    int      DMAStartCycle;
    int      DMAEndCycle;
    int      hardware_X;
    int      bgFetchStartCycle;
    int      bgFetchEndCycle;
    int      refreshStartCycle;
    int      spriteDmaCheckCycle1;
    int      spriteDmaCheckCycle2;
    int      spriteYExpansionToggleCycle;
    int      spriteMcBaseAdvanceCycle1;
    int      spriteMcBaseAdvanceCycle2;

    struct SpriteFetchTiming
    {
        int pointerCycle;
        VicBusPhase pointerPhase;

        int data0Cycle;
        VicBusPhase data0Phase;

        int data1Cycle;
        VicBusPhase data1Phase;

        int data2Cycle;
        VicBusPhase data2Phase;
    };

    SpriteFetchTiming spriteFetchTiming[8];

    uint8_t  spriteCpuStealPhaseMask;

    // Light pen hardware horizontal counter
    uint16_t lightPenCounterStart;
    uint16_t lightPenCounterPeriod;

    // Light pen continuous-low frame retrigger
    uint8_t lightPenFrameStartX;
};

inline constexpr ModeConfig NTSC_CONFIG =
{
    263,   // maxRasterLines - 6567R8
    65,    // cyclesPerLine
    60,    // frameRate
    251,   // vblankStartLine
    21,    // vblankEndLine
    200,   // visibleLines
    40,    // badLineCycles
    51,    // firstVisibleLine
    250,   // lastVisibleLine
    14,    // DMAStartCycle
    53,    // DMAEndCycle
    24,    // hardware_X
    14,    // bgFetchStartCycle
    53,    // bgFetchEndCycle
    10,    // refreshStartCycle

    55,    // spriteDmaCheckCycle1
    56,    // spriteDmaCheckCycle2
    54,    // spriteYExpansionToggleCycle
    14,    // spriteMcBaseAdvanceCycle1
    15,    // spriteMcBaseAdvanceCycle2

    {
        {56, VicBusPhase::Phi1,
         56, VicBusPhase::Phi2,
         57, VicBusPhase::Phi1,
         57, VicBusPhase::Phi2},

        {58, VicBusPhase::Phi1,
         58, VicBusPhase::Phi2,
         59, VicBusPhase::Phi1,
         59, VicBusPhase::Phi2},

        {60, VicBusPhase::Phi1,
         60, VicBusPhase::Phi2,
         61, VicBusPhase::Phi1,
         61, VicBusPhase::Phi2},

        {62, VicBusPhase::Phi1,
         62, VicBusPhase::Phi2,
         63, VicBusPhase::Phi1,
         63, VicBusPhase::Phi2},

        {64, VicBusPhase::Phi1,
         64, VicBusPhase::Phi2,
          0, VicBusPhase::Phi1,
          0, VicBusPhase::Phi2},

        { 1, VicBusPhase::Phi1,
          1, VicBusPhase::Phi2,
          2, VicBusPhase::Phi1,
          2, VicBusPhase::Phi2},

        { 3, VicBusPhase::Phi1,
          3, VicBusPhase::Phi2,
          4, VicBusPhase::Phi1,
          4, VicBusPhase::Phi2},

        { 5, VicBusPhase::Phi1,
          5, VicBusPhase::Phi2,
          6, VicBusPhase::Phi1,
          6, VicBusPhase::Phi2}
    }, // spriteFetchTiming

    SPRITE_STEAL_DATA0 | SPRITE_STEAL_DATA2,

    0x19C,  // lightPenCounterStart
    0x200,  // lightPenCounterPeriod
    0xD5    // lightPenFrameStartX
};

inline constexpr ModeConfig PAL_CONFIG =
{
    312,   // maxRasterLines
    63,    // cyclesPerLine
    50,    // frameRate
    251,   // vblankStartLine
    50,    // vblankEndLine
    200,   // visibleLines
    40,    // badLineCycles
    51,    // firstVisibleLine
    250,   // lastVisibleLine
    14,    // DMAStartCycle
    53,    // DMAEndCycle
    24,    // hardware_X
    14,    // bgFetchStartCycle
    53,    // bgFetchEndCycle
    10,    // refreshStartCycle

    54,    // spriteDmaCheckCycle1
    55,    // spriteDmaCheckCycle2
    54,    // spriteYExpansionToggleCycle
    14,    // spriteMcBaseAdvanceCycle1
    15,    // spriteMcBaseAdvanceCycle2

    {
        {55, VicBusPhase::Phi1,
         55, VicBusPhase::Phi2,
         56, VicBusPhase::Phi1,
         56, VicBusPhase::Phi2},

        {57, VicBusPhase::Phi1,
         57, VicBusPhase::Phi2,
         58, VicBusPhase::Phi1,
         58, VicBusPhase::Phi2},

        {59, VicBusPhase::Phi1,
         59, VicBusPhase::Phi2,
         60, VicBusPhase::Phi1,
         60, VicBusPhase::Phi2},

        { 0, VicBusPhase::Phi1,
          0, VicBusPhase::Phi2,
          1, VicBusPhase::Phi1,
          1, VicBusPhase::Phi2},

        { 2, VicBusPhase::Phi1,
          2, VicBusPhase::Phi2,
          3, VicBusPhase::Phi1,
          3, VicBusPhase::Phi2},

        { 4, VicBusPhase::Phi1,
          4, VicBusPhase::Phi2,
          5, VicBusPhase::Phi1,
          5, VicBusPhase::Phi2},

        { 6, VicBusPhase::Phi1,
          6, VicBusPhase::Phi2,
          7, VicBusPhase::Phi1,
          7, VicBusPhase::Phi2},

        { 8, VicBusPhase::Phi1,
          8, VicBusPhase::Phi2,
          9, VicBusPhase::Phi1,
          9, VicBusPhase::Phi2}
    }, // spriteFetchTiming

    SPRITE_STEAL_DATA0 | SPRITE_STEAL_DATA2,

    0x194,  // lightPenCounterStart
    0x1F8,  // lightPenCounterPeriod
    0xD1    // lightPenFrameStartX
};
#endif // VIDEOMODE_H_INCLUDED
