// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef MPS803_H
#define MPS803_H

#include "Printer/Printer.h"

class MPS803 : public Printer
{
    public:
        explicit MPS803(int deviceNumber = 4);
        ~MPS803() override;

        // Save-state serialization
        void saveState(StateWriter& wrtr) const override;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr) override;

        // Printer interface
        void reset() override;
        void receiveByte(uint8_t value) override;

        // Printer identification
        const char* getPrinterModelName() const noexcept override;

        // MPS-803 ROM loading
        bool loadROM(const std::string& path) override;

        void onSecondaryAddress(uint8_t sa) override;

        // Paper management
        void feedLine() override;
        void formFeed() override;
        void clearCurrentPage() override;
        void clearAllPages() override;

        inline int getPrintHeadX() const { return printHeadX; }
        inline int getPrintHeadY() const { return printHeadY; }

        inline bool isReverseMode() const { return reverseMode; }
        inline bool isDoubleWidth() const { return doubleWidth; }
        inline bool isBusinessMode() const { return characterMode == CharacterMode::LowercaseBusiness; }

        inline bool isGraphicsMode() const { return graphicsMode; }
        inline bool isQuoteMode() const { return quoteMode; }

        inline unsigned int getGraphicsRepeatCount() const { return graphicsRepeatCount; }

    private:
        // Printer specifications
        static constexpr int CHARACTERS_PER_LINE = 80;
        static constexpr int DOT_MATRIX_PINS = 7;
        static constexpr int CHARACTERS_PER_SECOND = 60;

        // Character ROM specifications
        static constexpr std::size_t ROM_SIZE = 4096;

        static constexpr std::size_t CHARSET_OFFSET = 0x0C3F;

        static constexpr std::size_t ROM_CHARACTER_COUNT = 160;

        static constexpr int CHARACTER_WIDTH = 6;
        static constexpr int CHARACTER_HEIGHT = 7;

        // Initial virtual paper configuration
        static constexpr int LINE_HEIGHT = 10;
        static constexpr int LINES_PER_PAGE = 70;
        static constexpr int PRINTABLE_WIDTH = CHARACTERS_PER_LINE * CHARACTER_WIDTH;
        static constexpr int PAGE_HEIGHT = LINES_PER_PAGE * LINE_HEIGHT;
        static constexpr int GRAPHICS_LINE_HEIGHT = 7;

        enum class CharacterMode : uint8_t
        {
            UppercaseGraphics,
            LowercaseBusiness
        };

        // Printer head position
        int printHeadX;
        int printHeadY;

        // Character printing state
        CharacterMode characterMode;

        // Last effective secondary address used for printing.
        uint8_t lastSecondaryAddress;

        bool reverseMode;
        bool doubleWidth;

        // Graphics printing state
        bool graphicsMode;
        bool quoteMode;

        // Graphics repetition
        bool awaitingRepeatCount;
        bool awaitingRepeatData;
        unsigned int graphicsRepeatCount;

        // Printhead positioning commands
        bool escapePending;
        bool dotAddressMode;

        int positionBytesRemaining;

        uint8_t positionHigh;

        // Pending absolute print position.
        bool positionPending;
        int pendingPrintPosition;

        // Graphics rendering
        void printGraphicsColumn(uint8_t value);

        // Command processing
        bool processPositioningByte(uint8_t value);
        bool processGraphicsByte(uint8_t value);

        void resetCommandState();

        // Character mapping
        int mapPETSCII(uint8_t value) const;

        // Print operations
        void printCharacter(uint8_t value);
        void carriageReturn();
        void lineFeed();
        void advancePage();
        void resetCharacterMode();
        void synchronizeCharacterMode();
        void explicitLineFeed();
        void applyPendingPosition();
        void cancelPendingPosition();
};

#endif // MPS803_H
