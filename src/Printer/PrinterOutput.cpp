// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/PrinterOutput.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>
#include "StateReader.h"
#include "StateWriter.h"

PrinterOutput::PrinterOutput(int width, int height) :
    pageWidth(width),
    pageHeight(height),
    dirty(true)
{
    if (width <= 0 || height <= 0)
        throw std::invalid_argument("Invalid printer paper dimensions!");

    if (static_cast<std::size_t>(width) > std::numeric_limits<std::size_t>::max() /  static_cast<std::size_t>(height))
        throw std::overflow_error("Printer paper dimensions overflow!");

    newPage();
}

PrinterOutput::~PrinterOutput() = default;

void PrinterOutput::saveState(StateWriter& wrtr) const
{
    wrtr.writeU32(1); // Paper state version

    wrtr.writeI32(pageWidth);
    wrtr.writeI32(pageHeight);

    wrtr.writeU32(static_cast<uint32_t>(pages.size()));

    for (const auto& page : pages)
        wrtr.writeVectorU8(page.pixels);
}

bool PrinterOutput::loadState(StateReader& rdr)
{
    uint32_t version = 0;
    int32_t width = 0;
    int32_t height = 0;
    uint32_t pageCount = 0;

    if (!rdr.readU32(version) || version != 1)
        return false;

    if (!rdr.readI32(width) || !rdr.readI32(height))
        return false;

    // Saved paper must match the printer model.
    if (width != pageWidth || height != pageHeight)
        return false;

    if (!rdr.readU32(pageCount))
        return false;

    if (pageCount == 0)
    return false;

    const std::size_t pixelCount = static_cast<std::size_t>(pageWidth) * static_cast<std::size_t>(pageHeight);

    // Each serialized page contains a U32 vector
    // length followed by its pixel data.
    const std::size_t bytesPerPage = sizeof(uint32_t) + pixelCount;
    const std::size_t remainingBytes = rdr.size() - rdr.cursor();

    // Reject impossible page counts before allocating.
    if (pageCount > remainingBytes / bytesPerPage)
        return false;

    std::vector<Page> restoredPages;

    restoredPages.reserve(pageCount);

    for (uint32_t i = 0; i < pageCount; ++i)
    {
        Page page;

        page.width = pageWidth;
        page.height = pageHeight;

        if (!rdr.readVectorU8(page.pixels))
            return false;

        if (page.pixels.size() != pixelCount)
            return false;

        restoredPages.push_back(std::move(page));
    }

    // Replace paper only after successful validation.
    pages = std::move(restoredPages);

    // Force the ImGui preview to refresh.
    dirty = true;

    return true;
}

PrinterOutput::Page PrinterOutput::createBlankPage() const
{
    Page page;

    page.width = pageWidth;
    page.height = pageHeight;

    // White paper = 255.
    const std::size_t pixelCount = static_cast<std::size_t>(pageWidth) * static_cast<std::size_t>(pageHeight);

    page.pixels.resize(pixelCount, 0xFF);

    return page;
}

void PrinterOutput::newPage()
{
    pages.push_back(createBlankPage());

    dirty = true;
}

void PrinterOutput::clearCurrentPage()
{
    auto& page = pages.back();

    std::fill(page.pixels.begin(), page.pixels.end(), 0xFF);

    dirty = true;
}

void PrinterOutput::clearAllPages()
{
    pages.clear();

    newPage();
}

void PrinterOutput::setDot(int x, int y)
{
    if (x < 0 || x >= pageWidth || y < 0 || y >= pageHeight)
        return;

    auto& page = pages.back();

    const std::size_t index = static_cast<std::size_t>(y) * pageWidth + x;

    // Black ink = 0.
    if (page.pixels[index] != 0x00)
    {
        page.pixels[index] = 0x00;

        dirty = true;
    }
}

bool PrinterOutput::getDot(int x, int y) const
{
    if (x < 0 || x >= pageWidth || y < 0 || y >= pageHeight)
        return false;

    const auto& page = pages.back();

    const std::size_t index = static_cast<std::size_t>(y) * pageWidth + x;

    return page.pixels[index] == 0x00;
}

void PrinterOutput::drawColumn(int x, int y, uint8_t pattern, int pinCount)
{
    pinCount = std::clamp(pinCount, 0, 8);

    for (int pin = 0; pin < pinCount; ++pin)
    {
        if (pattern & (1u << pin))
            setDot(x, y + pin);
    }
}

int PrinterOutput::getPageWidth() const
{
    return pageWidth;
}

int PrinterOutput::getPageHeight() const
{
    return pageHeight;
}

std::size_t PrinterOutput::getPageCount() const
{
    return pages.size();
}

std::size_t PrinterOutput::getCurrentPageIndex() const
{
    return pages.size() - 1;
}

const PrinterOutput::Page& PrinterOutput::getCurrentPage() const
{
    return pages.back();
}

const PrinterOutput::Page& PrinterOutput::getPage(std::size_t index) const
{
    return pages.at(index);
}

bool PrinterOutput::isDirty() const
{
    return dirty;
}

void PrinterOutput::clearDirty()
{
    dirty = false;
}
