// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef VERSION_H_INCLUDED
#define VERSION_H_INCLUDED

// Numerical version components
#define COMMODORE_VERSION_MAJOR 0
#define COMMODORE_VERSION_MINOR 9
#define COMMODORE_VERSION_PATCH 0
#define COMMODORE_VERSION_BUILD 1

// Release information
#define COMMODORE_VERSION_SUFFIX "-alpha"
#define COMMODORE_VERSION_PRERELEASE 1

// Version string helpers
#define COMMODORE_STRINGIFY_IMPL(x) #x
#define COMMODORE_STRINGIFY(x) COMMODORE_STRINGIFY_IMPL(x)

#define COMMODORE_VERSION_NUMERIC \
    COMMODORE_VERSION_MAJOR, \
    COMMODORE_VERSION_MINOR, \
    COMMODORE_VERSION_PATCH, \
    COMMODORE_VERSION_BUILD

#define COMMODORE_VERSION_STRING \
    COMMODORE_STRINGIFY(COMMODORE_VERSION_MAJOR) "." \
    COMMODORE_STRINGIFY(COMMODORE_VERSION_MINOR) "." \
    COMMODORE_STRINGIFY(COMMODORE_VERSION_PATCH) "." \
    COMMODORE_STRINGIFY(COMMODORE_VERSION_BUILD) \
    COMMODORE_VERSION_SUFFIX

#ifndef RC_INVOKED

struct VersionInfo
{
    static constexpr const char* NAME =
        "Commodore 64 Emulator by Christopher Broschard";

    static constexpr const char* VERSION =
        "v" COMMODORE_VERSION_STRING;

    static constexpr const char* BUILD_DATE = __DATE__;
    static constexpr const char* BUILD_TIME = __TIME__;
};

#endif // RC_INVOKED

#endif // VERSION_H_INCLUDED
