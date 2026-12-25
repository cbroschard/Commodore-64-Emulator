// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef APPLICATIONLOGGER_H
#define APPLICATIONLOGGER_H

#include <filesystem>
#include <fstream>
#include <mutex>
#include <streambuf>

class ApplicationLogger
{
    public:
        ApplicationLogger();
        ~ApplicationLogger();

        bool initialize(const std::filesystem::path& path);
        void shutdown();

        ApplicationLogger(const ApplicationLogger&) = delete;
        ApplicationLogger& operator=(const ApplicationLogger&) = delete;

    private:
        class TeeBuffer : public std::streambuf
        {
            public:
                TeeBuffer();

                void configure(std::streambuf* console, std::streambuf* file, std::mutex* mutex);

            protected:
                int_type overflow(int_type ch) override;

                std::streamsize xsputn(const char* data, std::streamsize count) override;

                int sync() override;

            private:
                std::streambuf* console_;
                std::streambuf* file_;
                std::mutex* mutex_;
        };

        std::ofstream logFile_;
        std::mutex mutex_;

        TeeBuffer coutBuffer_;
        TeeBuffer cerrBuffer_;
        TeeBuffer clogBuffer_;

        std::streambuf* originalCout_;
        std::streambuf* originalCerr_;
        std::streambuf* originalClog_;

        bool initialized_;
};

#endif // APPLICATIONLOGGER_H
