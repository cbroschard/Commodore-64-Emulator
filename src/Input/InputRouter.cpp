// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "Input/InputRouter.h"
#include "MonitorController.h"
#include "Input/InputManager.h"
#include "MediaManager.h"

InputRouter::InputRouter(std::atomic<bool>& uiPaused,
                         MonitorController* monitorCtl,
                         InputManager* input,
                         MediaManager* media,
                         VoidFn warmReset,
                         VoidFn coldReset,
                         VoidFn togglePause)
    : uiPaused_(uiPaused),
      monitorCtl_(monitorCtl),
      input_(input),
      media_(media),
      warmReset_(std::move(warmReset)),
      coldReset_(std::move(coldReset)),
      togglePause_(std::move(togglePause))
{

}

InputRouter::~InputRouter() = default;

bool InputRouter::handleEvent(const SDL_Event& ev)
{
    // Validate current mouse capture state.
    updateMouseCapture();

    // Controller hotplug.
    if (handleControllerHotplug_(ev))
        return true;

    // Mouse capture hotkey.
    if (handleMouseCaptureHotkey_(ev))
        return true;

    // Mouse events and focus loss.
    if (handleMouseEvents_(ev))
        return true;

    // Global emulator hotkeys.
    if (handleGlobalHotkeys_(ev))
        return true;

    // Let the monitor consume its events.
    if (monitorCtl_ && monitorCtl_->handleEvent(ev))
        return true;

    // Prevent non-emulator mouse events from reaching
    // the emulated control port.
    if (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
        return false;

    // Remaining keyboard and joystick input.
    if (input_)
    {
        const bool consumed = input_->handleEvent(ev);

        // A keyboard shortcut may have detached the mouse.
        updateMouseCapture();

        return consumed;
    }

    return false;
}

void InputRouter::attachWindowInstance(SDL_Window* window)
{
    if (window_ == window)
        return;

    if (window_ && !setMouseCaptured(false))
        return;

    window_ = window;
}

bool InputRouter::isMouseCaptured() const
{
    return window_ && SDL_GetWindowRelativeMouseMode(window_);
}

bool InputRouter::setMouseCaptured(bool captured)
{
    if (!window_)
        return false;

    if (captured)
    {
        if (!input_ || input_->getActiveMousePort() == 0)
            return false;

        // The light pen requires absolute host mouse coordinates.
        // Prevent relative mouse capture while it is attached.
        if (input_->isLightPenAttached())
            return false;

        if (SDL_GetKeyboardFocus() != window_)
            return false;

        if (uiPaused_.load(std::memory_order_relaxed))
            return false;

        // Do not capture while the ML Monitor is open.
        if (monitorCtl_ && monitorCtl_->isOpen())
            return false;
    }
    else if (input_)
        input_->clearHostMouseState();

    if (isMouseCaptured() == captured)
        return true;

    if (captured && input_)
        input_->setLightPenPressed(false);

    if (!SDL_SetWindowRelativeMouseMode(window_, captured))
    {
        SDL_LogError(SDL_LOG_CATEGORY_INPUT, "Unable to change mouse capture: %s", SDL_GetError());
        return false;
    }

    return true;
}

void InputRouter::updateMouseCapture()
{
    if (!isMouseCaptured())
        return;

    if (!input_ || input_->getActiveMousePort() == 0 || input_->isLightPenAttached() || uiPaused_.load(std::memory_order_relaxed) ||
        SDL_GetKeyboardFocus() != window_ || (monitorCtl_ && monitorCtl_->isOpen()))
    {
        setMouseCaptured(false);
    }
}

bool InputRouter::handleControllerHotplug_(const SDL_Event& ev)
{
    if (!input_) return false;

    if (ev.type == SDL_EVENT_GAMEPAD_ADDED)
    {
        input_->handleGamepadDeviceAdded(ev.gdevice.which);
        return true;
    }

    if (ev.type == SDL_EVENT_GAMEPAD_REMOVED)
    {
        input_->handleGamepadDeviceRemoved((SDL_JoystickID)ev.gdevice.which);
        return true;
    }

    return false;
}

bool InputRouter::handleGlobalHotkeys_(const SDL_Event& ev)
{
    // Only act on first KEYDOWN, like your current code
    if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat)
        return false;

    const SDL_Scancode sc = ev.key.scancode;
    const SDL_Keymod mods = static_cast<SDL_Keymod>(ev.key.mod);

    // F12 global monitor toggle
    if (sc == SDL_SCANCODE_F12)
    {
        setMouseCaptured(false);

        if (monitorCtl_)
            monitorCtl_->toggle();
        return true;
    }

    // CTRL-SPACE pause
    if ((mods & SDL_KMOD_CTRL) && sc == SDL_SCANCODE_SPACE)
    {
        setMouseCaptured(false);

        if (togglePause_) togglePause_();
        return true;
    }

    // CTRL+W warm reset
    if ((mods & SDL_KMOD_CTRL) && sc == SDL_SCANCODE_W)
    {
        if (warmReset_) warmReset_();
        return true;
    }

    // CTRL+SHIFT+R cold reset
    if ((mods & SDL_KMOD_CTRL) && (mods & SDL_KMOD_SHIFT) && sc == SDL_SCANCODE_R)
    {
        if (coldReset_) coldReset_();
        return true;
    }

    // ALT cassette controls (matches your current mappings)
    if ((mods & SDL_KMOD_ALT) && media_)
    {
        if (sc == SDL_SCANCODE_P) { media_->tapePlay();   return true; }
        if (sc == SDL_SCANCODE_S) { media_->tapeStop();   return true; }
        if (sc == SDL_SCANCODE_R) { media_->tapeRewind(); return true; }
        if (sc == SDL_SCANCODE_F) { media_->tapeFastForward(); return true; }
        if (sc == SDL_SCANCODE_E) { media_->tapeEject();  return true; }
    }

    return false;
}

bool InputRouter::handleMouseEvents_(const SDL_Event& ev)
{
    if (!window_ || !input_)
        return false;

    // Route absolute mouse input to the light pen.
    if (input_->isLightPenAttached() && !isMouseCaptured())
    {
        if (handleLightPenEvents_(ev))
            return true;
    }

    const SDL_WindowID mainWindowID = SDL_GetWindowID(window_);

    switch (ev.type)
    {
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        {
            if (ev.window.windowID == mainWindowID)
                setMouseCaptured(false);

            // Allow other window processing to continue.
            return false;
        }

        case SDL_EVENT_MOUSE_MOTION:
        {
            // Let other windows handle their own mouse events.
            if (ev.motion.windowID != mainWindowID)
                return false;

            // Forward only captured mouse movement.
            if (isMouseCaptured())
                input_->handleEvent(ev);

            return true;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        {
            if (ev.button.windowID != mainWindowID)
                return false;

            if (isMouseCaptured())
                input_->handleEvent(ev);

            return true;
        }

        default:
            return false;
    }
}

bool InputRouter::handleLightPenEvents_(const SDL_Event& ev)
{
    if (!window_ || !input_ || !input_->isLightPenAttached())
        return false;

    const SDL_WindowID mainWindowID = SDL_GetWindowID(window_);

    // Always allow the light pen to be released.
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.windowID == mainWindowID && ev.button.button == SDL_BUTTON_LEFT)
    {
        input_->setLightPenPressed(false);
        return true;
    }

    if (ev.type == SDL_EVENT_WINDOW_MOUSE_LEAVE || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    {
        if (ev.window.windowID == mainWindowID)
            input_->setLightPenPressed(false);

        return false;
    }

    if (uiPaused_.load(std::memory_order_relaxed) || (monitorCtl_ && monitorCtl_->isOpen()))
    {
        input_->setLightPenPressed(false);
        return false;
    }

    if (!lightPenCoordinateCallback_)
        return false;

    uint16_t rasterX = 0;
    uint16_t rasterY = 0;

    switch (ev.type)
    {
        case SDL_EVENT_MOUSE_MOTION:
        {
            if (ev.motion.windowID != mainWindowID)
                return false;

            if (!lightPenCoordinateCallback_(ev.motion.x, ev.motion.y, rasterX, rasterY))
            {
                input_->setLightPenPressed(false);
                return false;
            }

            input_->setLightPenPosition(rasterX, rasterY);
            return true;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        {
            if (ev.button.windowID != mainWindowID || ev.button.button != SDL_BUTTON_LEFT)
                return false;

            if (!lightPenCoordinateCallback_(ev.button.x, ev.button.y, rasterX, rasterY))
            {
                input_->setLightPenPressed(false);
                return false;
            }

            input_->setLightPenPosition(rasterX, rasterY);
            input_->setLightPenPressed(true);

            return true;
        }

        default:
            return false;
    }
}

bool InputRouter::handleMouseCaptureHotkey_(
    const SDL_Event& ev)
{
    if (!window_)
        return false;

    if (ev.type != SDL_EVENT_KEY_DOWN && ev.type != SDL_EVENT_KEY_UP)
        return false;

    if (ev.key.windowID != SDL_GetWindowID(window_))
        return false;

    const SDL_Keymod mods = static_cast<SDL_Keymod>(ev.key.mod);

    if (!(mods & SDL_KMOD_CTRL) || ev.key.scancode != SDL_SCANCODE_M)
        return false;

    if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
        setMouseCaptured(!isMouseCaptured());

    return true;
}
