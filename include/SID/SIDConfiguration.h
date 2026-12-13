// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SIDCONFIGURATION_H
#define SIDCONFIGURATION_H

#include <string>
#include <vector>
#include "SID/SIDManager.h"

class SIDConfiguration
{
    public:
        static bool save(const std::string& filename, const std::vector<SIDManager::SIDConfig>& configs);
        static bool load(const std::string& filename, std::vector<SIDManager::SIDConfig>& configs);
};

#endif // SIDCONFIGURATION_H
