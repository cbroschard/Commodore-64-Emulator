// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Printer/MPS803.h"

MPS803::MPS803(int deviceNumber) :
    Printer(deviceNumber, PRINTABLE_WIDTH, PAGE_HEIGHT)
{

}

MPS803::~MPS803() = default;

void MPS803::reset()
{
    Printer::reset();
}

void MPS803::receiveByte(uint8_t value)
{
    Printer::receiveByte(value);
}

const char* MPS803::getPrinterModelName() const noexcept
{
    return "MPS-803";
}

bool MPS803::loadROM(const std::string& path)
{
    return charset.loadROM(path, ROM_SIZE, CHARSET_OFFSET, ROM_CHARACTER_COUNT, CHARACTER_WIDTH, CHARACTER_HEIGHT);
}
