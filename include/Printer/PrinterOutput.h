// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PRINTEROUTPUT_H
#define PRINTEROUTPUT_H

#include <cstddef>
#include <cstdint>
#include <vector>

class StateReader;
class StateWriter;

class PrinterOutput
{
    public:
        struct Page
        {
            int width;
            int height;

            std::vector<uint8_t> pixels;
        };

        PrinterOutput(int width, int height);
        ~PrinterOutput();

        // Save-state serialization
        void saveState(StateWriter& wrtr) const;
        bool loadState(StateReader& rdr);

        // Paper management
        void newPage();
        void clearCurrentPage();
        void clearAllPages();

        // Dot rendering
        void setDot(int x, int y);
        bool getDot(int x, int y) const;

        // Vertical dot-matrix column
        void drawColumn(int x, int y,
                        uint8_t pattern, int pinCount);

        // Paper dimensions
        int getPageWidth() const;
        int getPageHeight() const;

        // Page access
        std::size_t getPageCount() const;
        std::size_t getCurrentPageIndex() const;

        const Page& getCurrentPage() const;
        const Page& getPage(std::size_t index) const;

        // Change tracking for the printer preview
        bool isDirty() const;
        void clearDirty();

    private:
        int pageWidth;
        int pageHeight;

        std::vector<Page> pages;

        bool dirty;

        Page createBlankPage() const;
};

#endif // PRINTEROUTPUT_H
