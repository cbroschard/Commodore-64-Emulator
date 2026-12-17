// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef HELPCENTER_H
#define HELPCENTER_H

#include <cstddef>

class HelpCenter
{
    public:
        HelpCenter() = default;
        ~HelpCenter() = default;

        void open();
        void draw();

        inline bool isOpen() const { return windowOpen_; }

    private:
        bool windowOpen_ = false;

        char searchBuffer_[256] = {};

        std::size_t selectedTopic_ = 0;

        bool matchesSearch(const char* text, const char* search) const;

        void drawNavigation();
        void drawSelectedTopic();
};

#endif // HELPCENTER_H
