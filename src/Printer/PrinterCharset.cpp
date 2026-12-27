// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/PrinterCharset.h"
#include <fstream>
#include <utility>

PrinterCharset::PrinterCharset() :
    characterCount(0),
    characterWidth(0),
    characterHeight(0),
    loaded(false)
{

}

PrinterCharset::~PrinterCharset() = default;

bool PrinterCharset::loadROM(const std::string& path, std::size_t romSize, std::size_t tableOffset, std::size_t newCharacterCount,
    int newCharacterWidth, int newCharacterHeight)
{
    // Validate character dimensions.
    if (newCharacterCount == 0 ||
        newCharacterWidth <= 0 ||
        newCharacterHeight <= 0 ||
        newCharacterHeight > 8)
        return false;

    if (tableOffset >= romSize)
        return false;

    const std::size_t width = static_cast<std::size_t>(newCharacterWidth);

    // Ensure the character table fits within the ROM.
    if (newCharacterCount > (romSize - tableOffset) / width)
        return false;

    const std::size_t tableSize = newCharacterCount * width;

    // Open ROM in binary mode.
    std::ifstream file(path, std::ios::binary | std::ios::ate);

    if (!file.is_open())
        return false;

    // Validate the complete ROM size.
    const auto fileSize = file.tellg();

    if (fileSize < 0 || static_cast<std::size_t>(fileSize) != romSize)
        return false;

    // Locate the character table.
    file.seekg(static_cast<std::streamoff>(tableOffset),
               std::ios::beg);

    if (!file)
        return false;

    // Read character patterns.
    std::vector<uint8_t> data(tableSize);

    if (!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(tableSize)))
        return false;

    // Remove bits outside the printhead height.
    const uint8_t mask = static_cast<uint8_t>((1u << newCharacterHeight) - 1u);

    for (auto& value : data)
        value &= mask;

    // Store the successfully loaded character table.
    characterData = std::move(data);

    characterCount = newCharacterCount;
    characterWidth = newCharacterWidth;
    characterHeight = newCharacterHeight;

    romPath = path;
    loaded = true;

    return true;
}

void PrinterCharset::unloadROM()
{
    characterData.clear();

    romPath.clear();

    characterCount = 0;
    characterWidth = 0;
    characterHeight = 0;

    loaded = false;
}

bool PrinterCharset::isLoaded() const
{
    return loaded;
}

std::size_t PrinterCharset::getCharacterCount() const
{
    return characterCount;
}

int PrinterCharset::getCharacterWidth() const
{
    return characterWidth;
}

int PrinterCharset::getCharacterHeight() const
{
    return characterHeight;
}

uint8_t PrinterCharset::getColumn(std::size_t character, int column) const
{
    if (!loaded || character >= characterCount || column < 0 || column >= characterWidth)
        return 0;

    const std::size_t offset = character * static_cast<std::size_t>(characterWidth) + static_cast<std::size_t>(column);

    return characterData[offset];
}

bool PrinterCharset::getDot(std::size_t character, int column, int row) const
{
    if (row < 0 || row >= characterHeight)
        return false;

    return (getColumn(character, column) & (1u << row)) != 0;
}

const std::string& PrinterCharset::getROMPath() const
{
    return romPath;
}
