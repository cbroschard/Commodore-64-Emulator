// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PRINTERCHARSET_H
#define PRINTERCHARSET_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class PrinterCharset
{
    public:
        PrinterCharset();
        ~PrinterCharset();

        // Character ROM management
        bool loadROM(const std::string& path, std::size_t romSize, std::size_t tableOffset, std::size_t newCharacterCount,
            int newCharacterWidth, int newCharacterHeight);

        void unloadROM();
        bool isLoaded() const;

        // Character information
        std::size_t getCharacterCount() const;
        int getCharacterWidth() const;
        int getCharacterHeight() const;

        // Character pattern access
        uint8_t getColumn(std::size_t character, int column) const;

        bool getDot(std::size_t character, int column, int row) const;

        // ROM information
        const std::string& getROMPath() const;

    private:
        std::vector<uint8_t> characterData;

        std::string romPath;

        std::size_t characterCount;

        int characterWidth;
        int characterHeight;

        bool loaded;
};

#endif // PRINTERCHARSET_H
