// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef PRINTEREXPORTER_H
#define PRINTEREXPORTER_H

#include <string>
#include <vector>
#include "Printer/PrinterOutput.h"
#include "Common/MediaError.h"

class PrinterExporter
{
    public:
        static MediaLoadResult exportPNG(const PrinterOutput::Page& page, const std::string& path);

        static MediaLoadResult exportPDF(const std::vector<PrinterOutput::Page>& pages, const std::string& path);

    private:
        static bool validatePage(const PrinterOutput::Page& page);

        static uint32_t calculateCRC32(const uint8_t* data, std::size_t size);
        static uint32_t calculateAdler32(const std::vector<uint8_t>& data);

        static void appendU32(std::vector<uint8_t>& data, uint32_t value);
        static void appendPNGChunk(std::vector<uint8_t>& output, const char* type, const std::vector<uint8_t>& data);

        static std::vector<uint8_t> compressZlib(const std::vector<uint8_t>& data);
};

#endif // PRINTEREXPORTER_H
