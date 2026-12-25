// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Common/ApplicationLogger.h"
#include <iostream>
#include <ctime>
#include <iomanip>

namespace fs = std::filesystem;

ApplicationLogger::TeeBuffer::TeeBuffer() :
    console_(nullptr),
    file_(nullptr),
    mutex_(nullptr)
{

}

void ApplicationLogger::TeeBuffer::configure(std::streambuf* console, std::streambuf* file, std::mutex* mutex)
{
    console_ = console;
    file_ = file;
    mutex_ = mutex;
}

ApplicationLogger::TeeBuffer::int_type ApplicationLogger::TeeBuffer::overflow(int_type ch)
{
    if (traits_type::eq_int_type(ch, traits_type::eof()))
        return traits_type::not_eof(ch);

    const char value = traits_type::to_char_type(ch);
    return xsputn(&value, 1) == 1 ? ch : traits_type::eof();
}

std::streamsize ApplicationLogger::TeeBuffer::xsputn(const char* data, std::streamsize count)
{
    std::lock_guard<std::mutex> lock(*mutex_);

    if (console_)
        console_->sputn(data, count);

    if (file_)
        return file_->sputn(data, count);

    return 0;
}

int ApplicationLogger::TeeBuffer::sync()
{
    std::lock_guard<std::mutex> lock(*mutex_);

    if (console_)
        console_->pubsync();

    return file_ ? file_->pubsync() : -1;
}

ApplicationLogger::ApplicationLogger() :
    originalCout_(nullptr),
    originalCerr_(nullptr),
    originalClog_(nullptr),
    initialized_(false)
{

}

ApplicationLogger::~ApplicationLogger()
{
    shutdown();
}

bool ApplicationLogger::initialize(const fs::path& path)
{
    if (initialized_)
        return true;

    try
    {
        if (!path.parent_path().empty())
            fs::create_directories(path.parent_path());

        // Preserve the previous session log.
        fs::path previousLog = path;
        previousLog.replace_extension(".previous.log");

        if (fs::exists(path))
        {
            if (fs::exists(previousLog))
                fs::remove(previousLog);

            fs::rename(path, previousLog);
        }

        logFile_.open(path, std::ios::out | std::ios::trunc);

        if (!logFile_.is_open())
            return false;

        originalCout_ = std::cout.rdbuf();
        originalCerr_ = std::cerr.rdbuf();
        originalClog_ = std::clog.rdbuf();

        coutBuffer_.configure(originalCout_, logFile_.rdbuf(), &mutex_);
        cerrBuffer_.configure(originalCerr_, logFile_.rdbuf(), &mutex_);
        clogBuffer_.configure(originalClog_, logFile_.rdbuf(), &mutex_);

        std::cout.rdbuf(&coutBuffer_);
        std::cerr.rdbuf(&cerrBuffer_);
        std::clog.rdbuf(&clogBuffer_);

        initialized_ = true;

        const std::time_t now = std::time(nullptr);

        std::cout
            << "========================================\n"
            << "Emulator session started: "
            << std::put_time(std::localtime(&now),
                             "%Y-%m-%d %H:%M:%S")
            << "\n"
            << "========================================\n"
            << std::endl;

        return true;
    }
    catch (...)
    {
        shutdown();
        return false;
    }
}

void ApplicationLogger::shutdown()
{
    if (!initialized_)
        return;

    std::cout << "\n[ApplicationLogger] Session ended."
              << std::endl;

    std::cout.flush();
    std::cerr.flush();
    std::clog.flush();

    // Restore the original streams before closing the file.
    std::cout.rdbuf(originalCout_);
    std::cerr.rdbuf(originalCerr_);
    std::clog.rdbuf(originalClog_);

    logFile_.close();

    initialized_ = false;
}
