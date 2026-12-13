// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef SIDCOMMAND_H
#define SIDCOMMAND_H

#include "Debug/MonitorCommand.h"

class SIDCommand : public MonitorCommand
{
    public:
        SIDCommand();
        virtual ~SIDCommand();

        int order() const override;

        std::string name() const override;
        std::string category() const override;
        std::string shortHelp() const override;
        std::string help() const override;

        void execute(MLMonitor& mon, const std::vector<std::string>& args) override;

    private:
        bool parseSIDID(const std::string& arg, uint8_t& id) const;
};

#endif // SIDCOMMAND_H
