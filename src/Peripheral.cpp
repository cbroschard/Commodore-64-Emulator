// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Peripheral.h"
#include "IEC/IECBus.h"

Peripheral::Peripheral() :
    deviceNumber(-1)
{

}

Peripheral::~Peripheral() = default;

const std::string& Peripheral::getLoadedDiskName() const
{
    static const std::string empty;
    return empty;
}

const char* Peripheral::getDriveTypeName() const noexcept
{
    return "None";
}

const char* Peripheral::getPrinterModelName() const noexcept
{
    return "None";
}
