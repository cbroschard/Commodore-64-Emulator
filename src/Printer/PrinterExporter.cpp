// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/PrinterExporter.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

bool PrinterExporter::validatePage(const PrinterOutput::Page& page)
{
    if (page.width <= 0 || page.height <= 0)
        return false;

    const auto width = static_cast<std::size_t>(page.width);
    const auto height = static_cast<std::size_t>(page.height);

    if (width > std::numeric_limits<std::size_t>::max() / height)
        return false;

    return page.pixels.size() == width * height;
}

void PrinterExporter::appendU32(
    std::vector<uint8_t>& data,
    uint32_t value)
{
    data.push_back((value >> 24) & 0xFF);
    data.push_back((value >> 16) & 0xFF);
    data.push_back((value >> 8) & 0xFF);
    data.push_back(value & 0xFF);
}

uint32_t PrinterExporter::calculateCRC32(const uint8_t* data, std::size_t size)
{
    uint32_t crc = 0xFFFFFFFFu;

    for (std::size_t i = 0; i < size; ++i)
    {
        crc ^= data[i];

        for (int bit = 0; bit < 8; ++bit)
        {
            if (crc & 1u)
                crc = (crc >> 1) ^ 0xEDB88320u;
            else
                crc >>= 1;
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

uint32_t PrinterExporter::calculateAdler32(const std::vector<uint8_t>& data)
{
    constexpr uint32_t MOD = 65521;

    uint32_t a = 1;
    uint32_t b = 0;

    for (uint8_t value : data)
    {
        a = (a + value) % MOD;
        b = (b + a) % MOD;
    }

    return (b << 16) | a;
}

void PrinterExporter::appendPNGChunk(std::vector<uint8_t>& output, const char* type, const std::vector<uint8_t>& data)
{
    if (data.size() > 0x7FFFFFFFu)
        throw std::runtime_error("PNG chunk too large.");

    appendU32(output, static_cast<uint32_t>(data.size()));

    const std::size_t crcStart = output.size();

    for (int i = 0; i < 4; ++i)
        output.push_back(static_cast<uint8_t>(type[i]));

    output.insert(output.end(), data.begin(), data.end());

    const uint32_t crc = calculateCRC32(output.data() + crcStart, output.size() - crcStart);

    appendU32(output, crc);
}

std::vector<uint8_t> PrinterExporter::compressZlib(const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> result;

    // zlib header: DEFLATE, no compression.
    result.push_back(0x78);
    result.push_back(0x01);

    std::size_t offset = 0;

    do
    {
        const std::size_t remaining = data.size() - offset;
        const uint16_t blockSize = static_cast<uint16_t>(std::min<std::size_t>(remaining, 65535));
        const bool finalBlock = offset + blockSize == data.size();

        // Stored DEFLATE block.
        result.push_back(finalBlock ? 0x01 : 0x00);

        const uint16_t inverseSize = static_cast<uint16_t>(~blockSize);

        result.push_back(blockSize & 0xFF);
        result.push_back((blockSize >> 8) & 0xFF);

        result.push_back(inverseSize & 0xFF);
        result.push_back((inverseSize >> 8) & 0xFF);

        result.insert(result.end(), data.begin() + offset, data.begin() + offset + blockSize);

        offset += blockSize;
    }
    while (offset < data.size());

    appendU32(result, calculateAdler32(data));

    return result;
}

MediaLoadResult PrinterExporter::exportPNG(const PrinterOutput::Page& page, const std::string& path)
{
    try
    {
        if (!validatePage(page))
            return MediaLoadResult::fail("Invalid printer page data.");

        if (path.empty())
            return MediaLoadResult::fail("No output filename specified.");

        if (std::filesystem::exists(path))
            return MediaLoadResult::fail("The output file already exists.");

        std::vector<uint8_t> png =
        {
            0x89, 0x50, 0x4E, 0x47,
            0x0D, 0x0A, 0x1A, 0x0A
        };

        // PNG image header.
        std::vector<uint8_t> header;

        appendU32(header, page.width);
        appendU32(header, page.height);

        header.push_back(8); // Bit depth
        header.push_back(0); // Grayscale
        header.push_back(0); // Compression method
        header.push_back(0); // Filter method
        header.push_back(0); // No interlace

        appendPNGChunk(png, "IHDR", header);

        // Prepare scanlines.
        std::vector<uint8_t> imageData;

        for (int y = 0; y < page.height; ++y)
        {
            // PNG filter type 0.
            imageData.push_back(0);

            const std::size_t offset = static_cast<std::size_t>(y) * page.width;

            imageData.insert(imageData.end(), page.pixels.begin() + offset, page.pixels.begin() + offset + page.width);
        }

        appendPNGChunk(png, "IDAT", compressZlib(imageData));
        appendPNGChunk(png, "IEND", {});

        // Write the finished PNG.
        std::ofstream file(path, std::ios::binary);

        if (!file)
            return MediaLoadResult::fail("Unable to create PNG file.");

        file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));

        file.close();

        if (!file)
            return MediaLoadResult::fail("Unable to write PNG file.");

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        return MediaLoadResult::fail(e.what());
    }
}

MediaLoadResult PrinterExporter::exportPDF(const std::vector<PrinterOutput::Page>& pages, const std::string& path)
{
    try
    {
        if (pages.empty())
            return MediaLoadResult::fail("No printed pages available.");

        if (path.empty())
            return MediaLoadResult::fail("No output filename specified.");

        if (std::filesystem::exists(path))
            return MediaLoadResult::fail("The output file already exists.");

        for (const auto& page : pages)
        {
            if (!validatePage(page))
                return MediaLoadResult::fail("Invalid printer page data.");
        }

        // US Letter paper dimensions in PDF points.
        constexpr int pageWidth = 612;
        constexpr int pageHeight = 792;

        constexpr double margin = 36.0;

        std::ofstream file(path, std::ios::binary);

        if (!file)
            return MediaLoadResult::fail("Unable to create PDF file.");

        file.imbue(std::locale::classic());

        // Object 1: Catalog
        // Object 2: Pages
        // Each printed page uses three more objects.
        const std::size_t objectCount = 2 + pages.size() * 3;

        std::vector<std::streamoff> offsets(objectCount + 1, 0);

        auto beginObject = [&](std::size_t number)
        {
            offsets[number] = static_cast<std::streamoff>(file.tellp());
            file << number << " 0 obj\n";
        };

        auto endObject = [&]()
        {
            file << "endobj\n";
        };

        // PDF header.
        file << "%PDF-1.4\n";
        file << "%\xE2\xE3\xCF\xD3\n";

        // Catalog.
        beginObject(1);

        file << "<< /Type /Catalog "
             << "/Pages 2 0 R >>\n";

        endObject();

        // Page tree.
        beginObject(2);

        file << "<< /Type /Pages "
             << "/Count " << pages.size()
             << " /Kids [ ";

        for (std::size_t i = 0; i < pages.size(); ++i)
            file << 3 + i * 3 << " 0 R ";

        file << "] >>\n";

        endObject();

        for (std::size_t i = 0; i < pages.size(); ++i)
        {
            const auto& page = pages[i];
            const std::size_t pageObject = 3 + i * 3;
            const std::size_t imageObject = pageObject + 1;
            const std::size_t contentObject = pageObject + 2;

            // Page dictionary.
            beginObject(pageObject);

            file << "<< /Type /Page "
                 << "/Parent 2 0 R "
                 << "/MediaBox [0 0 "
                 << pageWidth << " "
                 << pageHeight << "] "
                 << "/Resources << "
                 << "/XObject << /Im0 "
                 << imageObject << " 0 R >> >> "
                 << "/Contents "
                 << contentObject
                 << " 0 R >>\n";

            endObject();

            // Grayscale printer image.
            beginObject(imageObject);

            const auto compressed = compressZlib(page.pixels);

            file << "<< /Type /XObject "
                 << "/Subtype /Image "
                 << "/Width " << page.width << " "
                 << "/Height " << page.height << " "
                 << "/ColorSpace /DeviceGray "
                 << "/BitsPerComponent 8 "
                 << "/Interpolate false "
                 << "/Filter /FlateDecode "
                 << "/Length "
                 << compressed.size()
                 << " >>\nstream\n";

            file.write(reinterpret_cast<const char*>(compressed.data()), static_cast<std::streamsize>(compressed.size()));

            file << "\nendstream\n";

            endObject();

            // Scale image to fit the printable area.
            const double availableWidth = pageWidth - margin * 2.0;
            const double availableHeight = pageHeight - margin * 2.0;
            const double scale = std::min(availableWidth / page.width, availableHeight / page.height);
            const double imageWidth = page.width * scale;
            const double imageHeight = page.height * scale;
            const double x = (pageWidth - imageWidth) / 2.0;
            const double y = pageHeight - margin - imageHeight;

            std::ostringstream commands;

            commands.imbue(std::locale::classic());

            commands << std::fixed
                     << std::setprecision(4);

            commands << "q\n"
                     << imageWidth << " 0 0 "
                     << imageHeight << " "
                     << x << " " << y << " cm\n"
                     << "/Im0 Do\n"
                     << "Q\n";

            const std::string content = commands.str();

            // Page content stream.
            beginObject(contentObject);

            file << "<< /Length "
                 << content.size()
                 << " >>\nstream\n";

            file << content;

            file << "endstream\n";

            endObject();
        }

        // Cross-reference table.
        const std::streamoff xrefOffset = static_cast<std::streamoff>(file.tellp());

        file << "xref\n"
             << "0 " << objectCount + 1
             << "\n";

        file << "0000000000 65535 f \n";

        for (std::size_t i = 1; i <= objectCount; ++i)
        {
            file << std::setw(10)
                 << std::setfill('0')
                 << offsets[i]
                 << " 00000 n \n";
        }

        // Trailer.
        file << "trailer\n"
             << "<< /Size " << objectCount + 1
             << " /Root 1 0 R >>\n"
             << "startxref\n"
             << xrefOffset << "\n"
             << "%%EOF\n";

        file.close();

        if (!file)
            return MediaLoadResult::fail("Unable to write PDF file.");

        return MediaLoadResult::ok();
    }
    catch (const std::exception& e)
    {
        return MediaLoadResult::fail(e.what());
    }
}
