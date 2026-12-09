// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef INPUTROUTER_H
#define INPUTROUTER_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <SDL3/SDL.h>

// Forward declarations
class MonitorController;
class InputManager;
class MediaManager;

class InputRouter
{
    public:
        using VoidFn = std::function<void()>;
        using LightPenCoordinateFn = std::function<bool(float, float, uint16_t&, uint16_t&)>;

        InputRouter(std::atomic<bool>& uiPaused,
                    MonitorController* monitorCtl,
                    InputManager* input,
                    MediaManager* media,
                    VoidFn warmReset,
                    VoidFn coldReset,
                    VoidFn togglePause);

        virtual ~InputRouter();

        // Returns true if consumed (caller should "continue")
        bool handleEvent(const SDL_Event& ev);

        // Main emulator window
        void attachWindowInstance(SDL_Window* window);

        // Mouse capture
        bool setMouseCaptured(bool captured);
        bool isMouseCaptured() const;
        void updateMouseCapture();

        inline void setLightPenCoordinateCallback(LightPenCoordinateFn callback) { lightPenCoordinateCallback_ = std::move(callback); }

    private:
        std::atomic<bool>& uiPaused_;
        MonitorController* monitorCtl_ = nullptr;
        InputManager* input_ = nullptr;
        MediaManager* media_ = nullptr;
        SDL_Window* window_ = nullptr;

        VoidFn warmReset_;
        VoidFn coldReset_;
        VoidFn togglePause_;

        LightPenCoordinateFn lightPenCoordinateCallback_;

        bool handleGlobalHotkeys_(const SDL_Event& ev);
        bool handleControllerHotplug_(const SDL_Event& ev);
        bool handleMouseEvents_(const SDL_Event& ev);
        bool handleLightPenEvents_(const SDL_Event& ev);
        bool handleMouseCaptureHotkey_(const SDL_Event& ev);
};

#endif // INPUTROUTER_H
