// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/MPS803.h"

MPS803::MPS803(int deviceNumber) :
    Printer(deviceNumber, PRINTABLE_WIDTH, PAGE_HEIGHT),
    printHeadX(0),
    printHeadY(0),
    characterMode(CharacterMode::UppercaseGraphics),
    reverseMode(false),
    doubleWidth(false)
{

}

MPS803::~MPS803() = default;

void MPS803::reset()
{
    Printer::reset();

    characterMode = CharacterMode::UppercaseGraphics;

    reverseMode = false;
    doubleWidth = false;

    // Preserve physical paper and head position.
}

void MPS803::receiveByte(uint8_t value)
{
    if (!online)
        return;

    // Preserve the original received byte.
    Printer::receiveByte(value);

    switch (value)
    {
        // Carriage return
        case 0x0D:
            carriageReturn();
            return;

        // Line feed
        case 0x0A:
            lineFeed();
            return;

        // Double-width printing ON
        case 0x0E:
            doubleWidth = true;
            return;

        // Standard-width printing
        case 0x0F:
            doubleWidth = false;
            return;

        // Lowercase / business mode
        case 0x11:
            characterMode = CharacterMode::LowercaseBusiness;
            return;

        // Uppercase / graphics mode
        case 0x91:
            characterMode = CharacterMode::UppercaseGraphics;
            return;

        // Reverse printing ON
        case 0x12:
            reverseMode = true;
            return;

        // Reverse printing OFF
        case 0x92:
            reverseMode = false;
            return;

        default:
            break;
    }

    // Render printable PETSCII characters.
    printCharacter(value);
}

const char* MPS803::getPrinterModelName() const noexcept
{
    return "MPS-803";
}

bool MPS803::loadROM(const std::string& path)
{
    return charset.loadROM(path, ROM_SIZE, CHARSET_OFFSET, ROM_CHARACTER_COUNT, CHARACTER_WIDTH, CHARACTER_HEIGHT);
}

void MPS803::onSecondaryAddress(uint8_t sa)
{
    Printer::onSecondaryAddress(sa);

    if (!listening)
        return;

    resetCharacterMode();
}

int MPS803::mapPETSCII(uint8_t value) const
{
    const int group = value >> 5;
    const int offset = value & 0x1F;

    // Groups 0 and 4 contain control characters.
    if (group == 0 || group == 4)
        return -1;

    if (characterMode == CharacterMode::UppercaseGraphics)
    {
        switch (group)
        {
            case 1:
                return offset;

            case 2:
                return 32 + offset;

            case 3:
            case 6:
                return 128 + offset;

            case 5:
                return 96 + offset;

            case 7:
                // PETSCII PI character.
                if (value == 0xFF)
                    return 158;

                return 96 + offset;

            default:
                return -1;
        }
    }

    // Lowercase / business character mode.
    switch (group)
    {
        case 1:
            return offset;

        case 2:
            if (offset == 0 || offset >= 27)
                return 32 + offset;

            return 64 + offset;

        case 3:
        case 6:
            if (offset == 0)
                return 64;

            if (offset >= 27 && offset <= 29)
                return 128 + offset;

            if (offset >= 30)
                return 91 + (offset - 30);

            return 32 + offset;

        case 5:
        case 7:
            if (value == 0xFF)
                return 91;

            if (offset == 9)
                return 93;

            if (offset == 26)
                return 94;

            return 96 + offset;

        default:
            return -1;
    }
}

void MPS803::printCharacter(uint8_t value)
{
    if (!charset.isLoaded())
        return;

    const int character = mapPETSCII(value);

    if (character < 0 || static_cast<std::size_t>(character) >= charset.getCharacterCount())
        return;

    const int columnRepeat = doubleWidth ? 2 : 1;

    const int characterWidth =
        CHARACTER_WIDTH * columnRepeat;

    // Automatically wrap at the right margin.
    if (printHeadX + characterWidth > output.getPageWidth())
        carriageReturn();

    // Ensure the printhead fits on the paper.
    if (printHeadY + CHARACTER_HEIGHT > output.getPageHeight())
        advancePage();

    for (int column = 0; column < CHARACTER_WIDTH; ++column)
    {
        uint8_t pattern = charset.getColumn(character, column);

        // Invert the seven printable dots.
        if (reverseMode)
            pattern ^= 0x7F;

        // Render standard or double-width columns.
        for (int repeat = 0; repeat < columnRepeat; ++repeat)
        {
            output.drawColumn(printHeadX, printHeadY, pattern, CHARACTER_HEIGHT);
            ++printHeadX;
        }
    }
}

void MPS803::carriageReturn()
{
    printHeadX = 0;

    reverseMode = false;

    resetCharacterMode();

    lineFeed();
}

void MPS803::lineFeed()
{
    printHeadY += LINE_HEIGHT;

    if (printHeadY + CHARACTER_HEIGHT > output.getPageHeight())
        advancePage();
}

void MPS803::advancePage()
{
    output.newPage();

    printHeadX = 0;
    printHeadY = 0;
}

void MPS803::resetCharacterMode()
{
    characterMode = (currentSecondaryAddress == 7) ? CharacterMode::LowercaseBusiness : CharacterMode::UppercaseGraphics;
}
