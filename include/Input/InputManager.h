// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#ifndef INPUTMANAGER_H
#define INPUTMANAGER_H

class CIA1;
class Keyboard;
class MonitorController;
class SIDManager;

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <SDL3/SDL.h>
#include <string>
#include <unordered_map>
#include "ControlPort/ControlPort.h"
#include "Common/JoystickMapping.h"
#include "Common/PaddlesMapping.h"
#include "ControlPort/Mouse1351.h"
#include "ControlPort/Joystick.h"
#include "ControlPort/LightPen.h"
#include "ControlPort/Paddles.h"
#include "StateReader.h"
#include "StateWriter.h"

class InputManager
{
    public:
        InputManager();
        virtual ~InputManager();

        void closeGamepads() noexcept;

        inline void attachKeyboardInstance(Keyboard* instance) { keyb = instance; }
        inline void attachMonitorControllerInstance(MonitorController* instance) { monitorCtl = instance; }
        void attachCIA1Instance(CIA1* instance);
        void attachSIDInstance(SIDManager* instance);

        // Mouse attachment
        inline Mouse1351* getMouse1() const { return mouse1.get(); }
        inline Mouse1351* getMouse2() const { return mouse2.get(); }
        inline bool isMouse1Attached() const { return mouse1 != nullptr; }
        inline bool isMouse2Attached() const { return mouse2 != nullptr; }
        inline int getActiveMousePort() const { return activeMousePort; }
        inline float getMouseSensitivity() const { return mouseSensitivity; }
        void setMouseAttached(int port, bool flag);
        void setActiveMousePort(int port);
        void setMouseSensitivity(float sensitivity);

        inline Joystick* getJoy1() const { return joy1.get(); }
        inline Joystick* getJoy2() const { return joy2.get(); }
        inline bool isJoy1Attached() const { return joystick1Attached; }
        inline bool isJoy2Attached() const { return joystick2Attached; }

        inline bool isLightPenAttached() const { return lightPenAttached; }
        inline LightPen* getLightPen() const { return lightPen.get(); }

        inline bool isPaddles1Attached() const { return paddlesAttached[0]; }
        inline bool isPaddles2Attached() const { return paddlesAttached[1]; }

        inline void handleGamepadDeviceAdded(SDL_JoystickID instanceId) { onGamepadAdded(instanceId); }
        inline void handleGamepadDeviceRemoved(SDL_JoystickID instanceId) {  onGamepadRemoved(instanceId); }

        void saveState(StateWriter& wrtr) const;
        bool loadState(const StateReader::Chunk& chunk, StateReader& rdr);

        void postLoadState();

        bool handleEvent(const SDL_Event& ev);
        void tick();

        void resetInputState();
        void clearHostMouseState();

        void setJoystickAttached(int port, bool flag);
        void setJoystickConfig(int port, const JoystickMapping& cfg);

        void setLightPenAttached(int port, bool flag);
        void updateLightPenRaster(uint16_t x, uint16_t y);
        void setLightPenPosition(uint16_t x, uint16_t y);
        void setLightPenPressed(bool pressed);
        void setLightPenMonitorPressed(bool pressed);
        inline bool isLightPenMonitorPressed() const { return lightPenMonitorPressed; }

        void setPaddlesAttached(int port, bool flag);
        void setPaddlesConfig(int port, const PaddlesMapping& cfg);

        void assignPadToPort(SDL_Gamepad* pad, int port);
        void unassignPadFromPorts(SDL_JoystickID id);

        void clearPortPad(int port);
        void swapPortPads();

        inline ControlPort* getControlPort1() { return &controlPort1; }
        inline ControlPort* getControlPort2() { return &controlPort2; }

        SDL_Gamepad* getPad1() const { return pad1; }
        SDL_Gamepad* getPad2() const { return pad2; }

        inline Paddles* getPaddles1() const { return paddles1.get(); }
        inline Paddles* getPaddles2() const { return paddles2.get(); }

        // ML Monitor mouse diagnostics
        std::string dumpMouseState(int port = 0) const;

        // ML Monitor light pen diagnostics
        std::string dumpLightPenState() const;

    private:
        // Non-owning pointers
        CIA1* cia1;
        Keyboard* keyb;
        MonitorController* monitorCtl;
        SIDManager* sid;

        ControlPort controlPort1{1};
        ControlPort controlPort2{2};

        std::unique_ptr<Mouse1351> mouse1;
        std::unique_ptr<Mouse1351> mouse2;

        std::unique_ptr<Joystick> joy1;
        std::unique_ptr<Joystick> joy2;

        std::unique_ptr<LightPen> lightPen;

        std::unique_ptr<Paddles> paddles1;
        std::unique_ptr<Paddles> paddles2;

        // Host mouse state
        int activeMousePort;
        float mouseSensitivity;

        // Fractional mouse movement
        float mouseDeltaX;
        float mouseDeltaY;

        // Joystick state
        bool joystick1Attached;
        bool joystick2Attached;

        // LightPen state
        bool lightPenAttached;
        bool lightPenHostPressed;
        bool lightPenMonitorPressed;

        // Controller state
        JoystickMapping joy1Config;
        JoystickMapping joy2Config;
        std::unordered_map<SDL_Scancode, Joystick::direction> joyMap[3];

        PaddlesMapping paddlesConfig[2];
        bool paddlesAttached[2] = { false, false };
        std::unordered_map<SDL_Scancode, Paddles::Action> paddlesMap[3];

        // Gamepad routing
        SDL_Gamepad* pad1 = nullptr;
        SDL_Gamepad* pad2 = nullptr;

        SDL_JoystickID portPadId[3] = { 0, 0, 0 }; // [1]=port1, [2]=port2

        void updateJoystickFromGamepad(SDL_Gamepad* pad, Joystick* joy);
        SDL_JoystickID getInstanceId(SDL_Gamepad* pad);
        SDL_Gamepad* findPadByInstanceId(SDL_JoystickID id);

        // Gamepad hot plug handling
        void onGamepadAdded(SDL_JoystickID instanceId);
        void onGamepadRemoved(SDL_JoystickID instanceId);

        inline int16_t deadzone(int16_t v, int16_t dz = 8000) { return (std::abs((int)v) < dz) ? 0 : v; }

        void updatePaddlesFromKeyboard(Paddles* paddles, const PaddlesMapping& cfg, const bool* keys);

        // LightPen ML Monitor
        void syncLightPenPressed();

        // Mouse input helpers
        Mouse1351* getActiveMouse() const;
        bool handleMouseEvent(const SDL_Event& ev);
        void releaseMouseButtons();

        // Save state helpers
        void saveControlPortState(StateWriter& wrtr, const ControlPort& controlPort) const;
        bool readControlPortState(StateReader& rdr, int port, std::unique_ptr<ControlPortDevice>& device);
        void restoreControlPortDevice(int port, std::unique_ptr<ControlPortDevice> device);
};

#endif // INPUTMANAGER_H
