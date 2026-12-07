// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <cstring>
#include "Printer/MPS803.h"

MPS803::MPS803(int deviceNumber) :
    Printer(deviceNumber, PRINTABLE_WIDTH, PAGE_HEIGHT),
    printHeadX(0),
    printHeadY(0),
    characterMode(CharacterMode::UppercaseGraphics),
    lastSecondaryAddress(0xFF),
    reverseMode(false),
    doubleWidth(false),
    graphicsMode(false),
    quoteMode(false),
    awaitingRepeatCount(false),
    awaitingRepeatData(false),
    graphicsRepeatCount(1),
    escapePending(false),
    dotAddressMode(false),
    positionBytesRemaining(0),
    positionHigh(0),
    positionPending(false),
    pendingPrintPosition(0)
{

}

MPS803::~MPS803() = default;

void MPS803::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("P803");

    wrtr.writeU32(1); // MPS-803 state version

    // Save common printer state.
    savePrinterState(wrtr);

    // Printhead position.
    wrtr.writeI32(printHeadX);
    wrtr.writeI32(printHeadY);

    // Character mode.
    wrtr.writeU8(static_cast<uint8_t>(characterMode));

    wrtr.writeU8(lastSecondaryAddress);

    // Printing modes.
    wrtr.writeBool(reverseMode);
    wrtr.writeBool(doubleWidth);
    wrtr.writeBool(graphicsMode);
    wrtr.writeBool(quoteMode);

    // Graphics repetition.
    wrtr.writeBool(awaitingRepeatCount);
    wrtr.writeU32(graphicsRepeatCount);
    wrtr.writeBool(awaitingRepeatData);

    // Pending positioning commands.
    wrtr.writeBool(escapePending);
    wrtr.writeBool(dotAddressMode);

    wrtr.writeI32(positionBytesRemaining);
    wrtr.writeU8(positionHigh);
    wrtr.writeBool(positionPending);
    wrtr.writeI32(pendingPrintPosition);

    wrtr.endChunk();
}

bool MPS803::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "P803", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    auto restore = [&]() -> bool
    {
        uint32_t version = 0;

        if (!rdr.readU32(version) || version != 1)
            return false;

        // Restore common printer state.
        if (!loadPrinterState(rdr))
            return false;

        // Printhead position.
        int32_t x = 0;
        int32_t y = 0;

        if (!rdr.readI32(x) || !rdr.readI32(y))
            return false;

        if (x < 0 || x > output.getPageWidth() || y < 0 || y > output.getPageHeight() - CHARACTER_HEIGHT)
            return false;

        printHeadX = x;
        printHeadY = y;

        // Character mode.
        uint8_t mode = 0;

        if (!rdr.readU8(mode))
            return false;

        if (mode > static_cast<uint8_t>(CharacterMode::LowercaseBusiness))
            return false;

        characterMode = static_cast<CharacterMode>(mode);

        if (!rdr.readU8(lastSecondaryAddress))
            return false;

        if (lastSecondaryAddress != 0xFF && lastSecondaryAddress > 15)
            return false;

        // Printing modes.
        if (!rdr.readBool(reverseMode) || !rdr.readBool(doubleWidth) || !rdr.readBool(graphicsMode) || !rdr.readBool(quoteMode))
            return false;

        // Graphics repetition.
        if (!rdr.readBool(awaitingRepeatCount))
            return false;

        uint32_t repeatCount = 0;

        if (!rdr.readU32(repeatCount))
            return false;

        if (repeatCount == 0 || repeatCount > 256)
            return false;

        graphicsRepeatCount = repeatCount;

        if (!rdr.readBool(awaitingRepeatData))
            return false;
        // These two parser states are mutually exclusive.
        if (awaitingRepeatCount && awaitingRepeatData)
            return false;

        if ((awaitingRepeatCount || awaitingRepeatData) && !graphicsMode)
            return false;

        // Pending positioning commands.
        if (!rdr.readBool(escapePending) || !rdr.readBool(dotAddressMode))
            return false;

        int32_t remaining = 0;

        if (!rdr.readI32(remaining))
            return false;

        if (remaining < 0 || remaining > 2)
            return false;

        positionBytesRemaining = remaining;

        if (!rdr.readU8(positionHigh))
            return false;

        if (!rdr.readBool(positionPending))
            return false;

        int32_t restoredPosition = 0;

        if (!rdr.readI32(restoredPosition))
            return false;

        if (restoredPosition < 0 || restoredPosition >= output.getPageWidth())
            return false;

        pendingPrintPosition = restoredPosition;

        if (!positionPending && pendingPrintPosition != 0)
            return false;

        return rdr.cursor() == chunk.payloadOffset + chunk.length;
    };

    const bool success = restore();

    rdr.exitChunkPayload(chunk);

    return success;
}

void MPS803::reset()
{
    Printer::reset();

    characterMode = CharacterMode::UppercaseGraphics;
    lastSecondaryAddress = 0xFF;

    reverseMode = false;
    doubleWidth = false;

    resetCommandState();

    // Preserve printed paper, ROM and head position.
}

void MPS803::receiveByte(uint8_t value)
{
    if (!online)
        return;

    // Preserve the original received data.
    Printer::receiveByte(value);

    // Handle secondary address changes, including
    // printing without an explicit secondary address.
    synchronizeCharacterMode();

    // Positioning parameters take priority.
    if (processPositioningByte(value))
        return;

    // ESC is only valid before the positioning command.
    if (escapePending && value != 0x10)
        escapePending = false;

    // Handle repeat counts and bitmap data.
    if (processGraphicsByte(value))
        return;

    // Carriage return works even inside quote mode.
    if (value == 0x0D)
    {
        carriageReturn();
        return;
    }

    // Interpret control commands unless quote mode
    // is active during text printing.
    if (!quoteMode || graphicsMode)
    {
        switch (value)
        {
            // Enter bitmap graphics mode.
            case 0x08:
                cancelPendingPosition();

                graphicsMode = true;

                return;

            // Explicit Line feed.
            case 0x0A:
                explicitLineFeed();
                return;

            // Double-width text mode.
            case 0x0E:
                cancelPendingPosition();

                doubleWidth = true;
                graphicsMode = false;

                return;

            // Standard-width text mode.
            case 0x0F:
                cancelPendingPosition();

                doubleWidth = false;
                graphicsMode = false;

                return;

            // Absolute printhead positioning.
            case 0x10:
                dotAddressMode = escapePending;
                positionBytesRemaining = 2;
                escapePending = false;
                return;

            // Lowercase / business character mode.
            case 0x11:
                if (!graphicsMode)
                    characterMode = CharacterMode::LowercaseBusiness;
                return;

            // Reverse printing ON.
            case 0x12:
                if (!graphicsMode)
                    reverseMode = true;
                return;

            // Repeat graphics column (SUB).
            // Valid only in bitmap graphics mode.
            case 0x1A:
            {
                if (graphicsMode)
                {
                    awaitingRepeatCount = true;
                    graphicsRepeatCount = 1;
                }
                return;
            }

            // Escape command.
            case 0x1B:
                escapePending = true;
                return;

            // Uppercase / graphics character mode.
            case 0x91:
                if (!graphicsMode)
                    characterMode = CharacterMode::UppercaseGraphics;
                return;

            // Reverse printing OFF.
            case 0x92:
                if (!graphicsMode)
                    reverseMode = false;
                return;

            default:
                break;
        }
    }

    // Ordinary printable characters are ignored
    // while bitmap graphics mode is active.
    if (graphicsMode)
        return;

    // Toggle quote mode.
    if (value == 0x22)
    {
        quoteMode = !quoteMode;
        printCharacter(value);
        return;
    }

    // Print control codes visibly in quote mode.
    if (quoteMode)
    {
        if (value <= 0x1F || (value >= 0x80 && value <= 0x9F))
        {
            const bool previousReverse = reverseMode;

            reverseMode = true;

            const uint8_t character = value <= 0x1F ? value + 0x40 : value - 0x20;

            printCharacter(character);
            reverseMode = previousReverse;
            return;
        }
    }

    // Ignore unsupported control codes.
    if (value <= 0x1F || (value >= 0x80 && value <= 0x9F))
        return;

    // Render an ordinary PETSCII character.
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

    synchronizeCharacterMode();
}

void MPS803::feedLine()
{
    lineFeed();
}

void MPS803::formFeed()
{
    advancePage();
}

void MPS803::clearCurrentPage()
{
    cancelPendingPosition();

    output.clearCurrentPage();

    printHeadX = 0;
    printHeadY = 0;
}

void MPS803::clearAllPages()
{
    cancelPendingPosition();

    output.clearAllPages();

    printHeadX = 0;
    printHeadY = 0;
}

void MPS803::printGraphicsColumn(uint8_t value)
{
    // Apply any pending absolute position.
    applyPendingPosition();

    // Bit 7 identifies graphics data.
    // Bits 0-6 represent the seven printhead pins.
    const uint8_t pattern = value & 0x7F;

    const unsigned int repeatCount = graphicsRepeatCount == 0 ? 1 : graphicsRepeatCount;

    graphicsRepeatCount = 1;

    for (unsigned int i = 0; i < repeatCount; ++i)
    {
        // Wrap when reaching the right margin.
        if (printHeadX >= output.getPageWidth())
            lineFeed();

        // Advance paper if the printhead no longer fits.
        if (printHeadY + CHARACTER_HEIGHT > output.getPageHeight())
            advancePage();

        output.drawColumn(printHeadX, printHeadY, pattern, CHARACTER_HEIGHT);
        ++printHeadX;
    }
}

bool MPS803::processPositioningByte(uint8_t value)
{
    if (positionBytesRemaining == 0)
        return false;

    // Receive the first positioning parameter.
    if (positionBytesRemaining == 2)
    {
        positionHigh = value;
        positionBytesRemaining = 1;

        return true;
    }

    int newPosition = 0;
    bool valid = true;

    if (dotAddressMode)
    {
        // Nine-bit absolute dot positioning.
        newPosition = (static_cast<int>(positionHigh & 0x01) << 8) | value;
    }
    else
    {
        // Two decimal PETSCII digits.
        if (positionHigh >= '0' && positionHigh <= '9' && value >= '0' && value <= '9')
        {
            const int column = (positionHigh - '0') * 10 + (value - '0');
            newPosition = column * CHARACTER_WIDTH;
        }
        else
            valid = false;
    }

    // Store the designation without immediately
    // moving the printhead.
    if (valid && newPosition >= 0 && newPosition < output.getPageWidth())
    {
        pendingPrintPosition = newPosition;
        positionPending = true;
    }

    positionBytesRemaining = 0;
    dotAddressMode = false;
    escapePending = false;
    positionHigh = 0;

    return true;
}

bool MPS803::processGraphicsByte(uint8_t value)
{
    if (awaitingRepeatCount)
    {
        graphicsRepeatCount = value == 0 ? 256u : static_cast<unsigned int>(value);

        awaitingRepeatCount = false;
        awaitingRepeatData = true;
        return true;
    }

    if (awaitingRepeatData)
    {
        awaitingRepeatData = false;

        // The repeated data must be a valid
        // bit-image graphics byte.
        if (graphicsMode && (value & 0x80))
            printGraphicsColumn(value);
        else
            graphicsRepeatCount = 1;
        return true;
    }

    if (graphicsMode && (value & 0x80))
    {
        printGraphicsColumn(value);
        return true;
    }

    return false;
}

void MPS803::resetCommandState()
{
    cancelPendingPosition();

    graphicsMode = false;
    quoteMode = false;

    awaitingRepeatCount = false;
    awaitingRepeatData  = false;
    graphicsRepeatCount = 1;

    escapePending = false;
    dotAddressMode = false;

    positionBytesRemaining = 0;
    positionHigh = 0;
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

    // Apply any pending absolute position.
    applyPendingPosition();

    const int columnRepeat = doubleWidth ? 2 : 1;
    const int characterWidth = CHARACTER_WIDTH * columnRepeat;

    // Automatically wrap at the right margin.
    if (printHeadX + characterWidth > output.getPageWidth())
        lineFeed();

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
    reverseMode = false;
    quoteMode = false;

    resetCharacterMode();

    lineFeed();
}

void MPS803::lineFeed()
{
    cancelPendingPosition();

    printHeadX = 0;
    printHeadY += graphicsMode ? GRAPHICS_LINE_HEIGHT : LINE_HEIGHT;

    if (printHeadY + CHARACTER_HEIGHT > output.getPageHeight())
        advancePage();
}

void MPS803::advancePage()
{
    cancelPendingPosition();

    output.newPage();

    printHeadX = 0;
    printHeadY = 0;
}

void MPS803::resetCharacterMode()
{
    characterMode = lastSecondaryAddress == 7 ? CharacterMode::LowercaseBusiness : CharacterMode::UppercaseGraphics;
}

void MPS803::synchronizeCharacterMode()
{
    // An omitted secondary address defaults to 0.
    const uint8_t secondaryAddress = currentSecondaryAddress == 0xFF ? 0 : static_cast<uint8_t>(currentSecondaryAddress);

    // Preserve local character mode when the
    // secondary address has not changed.
    if (secondaryAddress == lastSecondaryAddress)
        return;

    lastSecondaryAddress = secondaryAddress;

    resetCharacterMode();
}

void MPS803::explicitLineFeed()
{
    // Explicit print commands cancel local
    // character mode and reverse printing.
    reverseMode = false;

    resetCharacterMode();

    lineFeed();
}

void MPS803::applyPendingPosition()
{
    if (!positionPending)
        return;

    printHeadX = pendingPrintPosition;

    cancelPendingPosition();
}

void MPS803::cancelPendingPosition()
{
    positionPending = false;
    pendingPrintPosition = 0;
}
