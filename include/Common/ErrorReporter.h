// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef ERRORREPORTER_H
#define ERRORREPORTER_H

#include <string>

class ErrorReporter
{
    public:
        static void showError(const std::string& title, const std::string& message);
        static void showWarning(const std::string& title, const std::string& message);
        static void showFatalError(const std::string& message);
};

#endif // ERRORREPORTER_H
