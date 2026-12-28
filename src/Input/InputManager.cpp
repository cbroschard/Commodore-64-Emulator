// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include <iomanip>
#include <cmath>
#include <cstring>
#include <sstream>
#include <utility>
#include "CIA1.h"
#include "Input/InputManager.h"
#include "Input/Keyboard.h"
#include "MonitorController.h"
#include "SID/SIDManager.h"

InputManager::InputManager() :
    cia1(nullptr),
    keyb(nullptr),
    monitorCtl(nullptr),
    sid(nullptr),
    activeMousePort(0),
    mouseSensitivity(1.0f),
    mouseDeltaX(0.0f),
    mouseDeltaY(0.0f),
    joystick1Attached(false),
    joystick2Attached(false),
    lightPenAttached(false),
    lightPenHostPressed(false),
    lightPenMonitorPressed(false)
{

}

InputManager::~InputManager()
{
    closeGamepads();
}

void InputManager::closeGamepads() noexcept
{
    if (pad1)
    {
        SDL_CloseGamepad(pad1);
        pad1 = nullptr;
    }

    if (pad2)
    {
        SDL_CloseGamepad(pad2);
        pad2 = nullptr;
    }

    portPadId[1] = 0;
    portPadId[2] = 0;
}

void InputManager::attachCIA1Instance(CIA1* instance)
{
    cia1 = instance;

    if (cia1)
    {
        cia1->attachControlPort1Instance(&controlPort1);
        cia1->attachControlPort2Instance(&controlPort2);
    }
}

void InputManager::attachSIDInstance(SIDManager* instance)
{
    sid = instance;

    if (sid)
    {
        sid->attachControlPort1Instance(&controlPort1);
        sid->attachControlPort2Instance(&controlPort2);
    }
}

void InputManager::saveState(StateWriter& wrtr) const
{
    wrtr.beginChunk("INPT");
    wrtr.writeU32(2);

    // -----------------------------------------
    // Legacy version 1 fields
    // -----------------------------------------

    wrtr.writeU8(joystick1Attached ? 1 : 0);
    wrtr.writeU8(joystick2Attached ? 1 : 0);

    auto saveJoystickMapping =
        [&](const JoystickMapping& cfg)
    {
        wrtr.writeI32(static_cast<int32_t>(cfg.up));
        wrtr.writeI32(static_cast<int32_t>(cfg.down));
        wrtr.writeI32(static_cast<int32_t>(cfg.left));
        wrtr.writeI32(static_cast<int32_t>(cfg.right));
        wrtr.writeI32(static_cast<int32_t>(cfg.fire));
    };

    saveJoystickMapping(joy1Config);
    saveJoystickMapping(joy2Config);

    // -----------------------------------------
    // Version 2: Paddle keyboard mappings
    // -----------------------------------------

    auto savePaddlesMapping =
        [&](const PaddlesMapping& cfg)
    {
        wrtr.writeI32(static_cast<int32_t>(cfg.decreaseX));
        wrtr.writeI32(static_cast<int32_t>(cfg.increaseX));
        wrtr.writeI32(static_cast<int32_t>(cfg.decreaseY));
        wrtr.writeI32(static_cast<int32_t>(cfg.increaseY));
        wrtr.writeI32(static_cast<int32_t>(cfg.buttonX));
        wrtr.writeI32(static_cast<int32_t>(cfg.buttonY));
    };

    savePaddlesMapping(paddlesConfig[0]);
    savePaddlesMapping(paddlesConfig[1]);

    // -----------------------------------------
    // Version 2: Host mouse configuration
    // -----------------------------------------

    wrtr.writeU8(static_cast<uint8_t>(activeMousePort));

    wrtr.writeF64(static_cast<double>(mouseSensitivity));

    wrtr.writeF64(static_cast<double>(mouseDeltaX));
    wrtr.writeF64(static_cast<double>(mouseDeltaY));

    // -----------------------------------------
    // Version 2: Physical control port devices
    // -----------------------------------------

    saveControlPortState(wrtr, controlPort1);
    saveControlPortState(wrtr, controlPort2);

    wrtr.endChunk();
}

bool InputManager::loadState(const StateReader::Chunk& chunk, StateReader& rdr)
{
    if (std::memcmp(chunk.tag, "INPT", 4) != 0)
        return false;

    rdr.enterChunkPayload(chunk);

    auto fail = [&]() -> bool
    {
        rdr.exitChunkPayload(chunk);
        return false;
    };

    // -----------------------------------------
    // Validate chunk version
    // -----------------------------------------

    uint32_t ver = 0;

    if (!rdr.readU32(ver))
        return fail();

    if (ver != 1 && ver != 2)
        return fail();

    // -----------------------------------------
    // Temporary restoration state
    // -----------------------------------------

    uint8_t j1 = 0;
    uint8_t j2 = 0;

    JoystickMapping savedJoy1 = joy1Config;
    JoystickMapping savedJoy2 = joy2Config;

    PaddlesMapping savedPaddles1 = paddlesConfig[0];
    PaddlesMapping savedPaddles2 = paddlesConfig[1];

    uint8_t savedActiveMousePort = 0;

    double savedSensitivity = 1.0;
    double savedDeltaX = 0.0;
    double savedDeltaY = 0.0;

    std::unique_ptr<ControlPortDevice> savedDevice1;
    std::unique_ptr<ControlPortDevice> savedDevice2;

    // -----------------------------------------
    // Read validated SDL scancode
    // -----------------------------------------

    auto readScancode = [&](SDL_Scancode& scancode) -> bool
    {
        int32_t value = 0;

        if (!rdr.readI32(value))
            return false;

        if (value < 0 || value >= static_cast<int32_t>(SDL_SCANCODE_COUNT))
            return false;

        scancode = static_cast<SDL_Scancode>(value);

        return true;
    };

    // -----------------------------------------
    // Legacy joystick attachment flags
    // -----------------------------------------

    if (!rdr.readU8(j1))
        return fail();

    if (!rdr.readU8(j2))
        return fail();

    if (j1 > 1 || j2 > 1)
        return fail();

    // -----------------------------------------
    // Joystick mappings
    // -----------------------------------------

    auto readJoystickMapping = [&](JoystickMapping& cfg) -> bool
    {
        return
            readScancode(cfg.up) &&
            readScancode(cfg.down) &&
            readScancode(cfg.left) &&
            readScancode(cfg.right) &&
            readScancode(cfg.fire);
    };

    if (!readJoystickMapping(savedJoy1))
        return fail();

    if (!readJoystickMapping(savedJoy2))
        return fail();

    // -----------------------------------------
    // Version 1 compatibility
    // -----------------------------------------

    if (ver == 1)
    {
        // Version 1 contains joystick attachment
        // flags, but no internal peripheral state.

        if (j1 != 0)
            savedDevice1 = std::make_unique<Joystick>(1);

        if (j2 != 0)
            savedDevice2 = std::make_unique<Joystick>(2);
    }

    // -----------------------------------------
    // Version 2 peripheral state
    // -----------------------------------------

    if (ver == 2)
    {
        auto readPaddlesMapping = [&](PaddlesMapping& cfg) -> bool
        {
            return
                readScancode(cfg.decreaseX) &&
                readScancode(cfg.increaseX) &&
                readScancode(cfg.decreaseY) &&
                readScancode(cfg.increaseY) &&
                readScancode(cfg.buttonX) &&
                readScancode(cfg.buttonY);
        };

        if (!readPaddlesMapping(savedPaddles1))
            return fail();

        if (!readPaddlesMapping(savedPaddles2))
            return fail();

        // -------------------------------------
        // Host mouse configuration
        // -------------------------------------

        if (!rdr.readU8(savedActiveMousePort))
            return fail();

        if (savedActiveMousePort > 2)
            return fail();

        if (!rdr.readF64(savedSensitivity))
            return fail();

        if (!rdr.readF64(savedDeltaX))
            return fail();

        if (!rdr.readF64(savedDeltaY))
            return fail();

        // Validate floating-point values.

        if (!std::isfinite(savedSensitivity) || !std::isfinite(savedDeltaX) || !std::isfinite(savedDeltaY))
            return fail();

        if (savedSensitivity < static_cast<double>(0.1f) || savedSensitivity > 5.0)
            return fail();

        // Fractional movement must be within
        // the range (-1.0, +1.0).

        if (std::abs(savedDeltaX) >= 1.0 || std::abs(savedDeltaY) >= 1.0)
            return fail();

        // -------------------------------------
        // Restore devices into temporary objects
        // -------------------------------------

        if (!readControlPortState(rdr, 1, savedDevice1))
            return fail();

        if (!readControlPortState(rdr, 2, savedDevice2))
            return fail();

        // -------------------------------------
        // Validate device configuration
        // -------------------------------------

        auto isMouse = [](const std::unique_ptr<ControlPortDevice>& device)
        {
            return device && device->getDeviceType() == ControlPortDeviceType::Mouse1351;
        };

        auto isJoystick = [](const std::unique_ptr<ControlPortDevice>& device)
        {
            return device && device->getDeviceType() == ControlPortDeviceType::Joystick;
        };

        // Ensure legacy flags match the new
        // authoritative device identifiers.

        if ((j1 != 0) != isJoystick(savedDevice1))
            return fail();

        if ((j2 != 0) != isJoystick(savedDevice2))
            return fail();

        // Active mouse port must contain a mouse.

        if (savedActiveMousePort == 1 && !isMouse(savedDevice1))
            return fail();

        if (savedActiveMousePort == 2 && !isMouse(savedDevice2))
            return fail();
    }

    // -----------------------------------------
    // Validate complete chunk consumption
    // -----------------------------------------

    if (rdr.cursor() != chunk.payloadOffset + chunk.length)
        return fail();

    rdr.exitChunkPayload(chunk);

    // =========================================
    // All serialized data has been validated.
    // Apply the restored configuration.
    // =========================================

    setJoystickConfig(1, savedJoy1);
    setJoystickConfig(2, savedJoy2);

    setPaddlesConfig(0, savedPaddles1);
    setPaddlesConfig(1, savedPaddles2);

    // Restore physical control port peripherals.

    restoreControlPortDevice(1, std::move(savedDevice1));
    restoreControlPortDevice(2, std::move(savedDevice2));

    // Restore host mouse configuration directly.
    // Do not use setActiveMousePort() here because
    // it resets buttons and fractional movement.

    activeMousePort = static_cast<int>(savedActiveMousePort);
    mouseSensitivity = static_cast<float>(savedSensitivity);
    mouseDeltaX = static_cast<float>(savedDeltaX);
    mouseDeltaY = static_cast<float>(savedDeltaY);

    // -----------------------------------------
    // Restore host gamepad routing
    // -----------------------------------------

    // Match the existing default gamepad routing.
    // Do not replace restored mice or paddles.

    if (pad1 && joystick2Attached)
        portPadId[2] = getInstanceId(pad1);

    if (pad2 && joystick1Attached)
        portPadId[1] = getInstanceId(pad2);

    return true;
}

void InputManager::postLoadState()
{
    // Synchronize attached peripherals with CIA output levels.
    controlPort1.syncDeviceOutputs();
    controlPort2.syncDeviceOutputs();

    // Prevent restored host keyboard keys from remaining pressed.
    if (keyb)
        keyb->resetKeyboard();

    // Release joystick buttons and directions.
    // Do not reset the entire control port.
    if (joy1)
        joy1->setState(0xFF);

    if (joy2)
        joy2->setState(0xFF);

    // Release paddle buttons without resetting their positions.
    if (paddles1)
    {
        paddles1->setButtonX(false);
        paddles1->setButtonY(false);
    }

    if (paddles2)
    {
        paddles2->setButtonX(false);
        paddles2->setButtonY(false);
    }

    // Do not retain simulated monitor input across state loads.
    lightPenMonitorPressed = false;

    // Release mouse buttons without resetting position counters.
    releaseMouseButtons();

    // Reconcile the resolved PB4 signal after releasing
    // all transient host and monitor input.
    //
    // Do not generate a new light pen latch or interrupt
    // during save-state restoration.
    if (cia1)
        cia1->synchronizeLightPenInput();

    // Validate active mouse routing.
    if (activeMousePort == 1 && !mouse1)
        activeMousePort = 0;

    if (activeMousePort == 2 && !mouse2)
        activeMousePort = 0;
}

bool InputManager::handleEvent(const SDL_Event& ev)
{
    // Prevent stuck mouse buttons on focus loss.
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    {
        releaseMouseButtons();

        mouseDeltaX = 0.0f;
        mouseDeltaY = 0.0f;
    }

    if (monitorCtl && monitorCtl->handleEvent(ev))
        return true;

    // Commodore 1351 mouse input
    if (handleMouseEvent(ev))
        return true;

    if ((ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && !ev.key.repeat)
    {
        const SDL_Scancode sc = ev.key.scancode;
        const bool down = (ev.type == SDL_EVENT_KEY_DOWN);

        auto mods = SDL_GetModState();
        const auto* ks = SDL_GetKeyboardState(nullptr);

        // Mouse attachment hotkeys
        if ((mods & SDL_KMOD_ALT) && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_1 || sc == SDL_SCANCODE_2))
        {
            if (sc == SDL_SCANCODE_M || ks[SDL_SCANCODE_M])
            {
                if (down && ks[SDL_SCANCODE_M])
                {
                    if (sc == SDL_SCANCODE_1)
                        setMouseAttached(1, !isMouse1Attached());
                    else if (sc == SDL_SCANCODE_2)
                        setMouseAttached(2, !isMouse2Attached());
                }

                return true;
            }
        }

        if ((mods & SDL_KMOD_ALT) && (sc == SDL_SCANCODE_J || sc == SDL_SCANCODE_1 || sc == SDL_SCANCODE_2))
        {
            if (down && ks[SDL_SCANCODE_J])  // only on key-down of 1 or 2
            {
                if (sc == SDL_SCANCODE_1)
                    setJoystickAttached(1, !joystick1Attached);
                else if (sc == SDL_SCANCODE_2)
                    setJoystickAttached(2, !joystick2Attached);
            }

            return true; // never pass J,1,2 through to the C-64
        }

        // Joystick input
        for (int port = 1; port <= 2; ++port)
        {
            auto& joyPtr = (port == 1 ? joy1 : joy2);
            if (!joyPtr) continue;

            // If a controller is assigned to this port, DO NOT consume joystick key mappings.
            // Let the key fall through to the C64 keyboard instead.
            if (findPadByInstanceId(portPadId[port]) != nullptr)
                continue;

            auto it = joyMap[port].find(sc);
            if (it != joyMap[port].end())
            {
                uint8_t state = joyPtr->getState();
                if (down) state &= ~it->second;
                else      state |=  it->second;
                joyPtr->setState(state);
                return true;
            }
        }

        if (keyb)
        {
            if (down) keyb->handleKeyDown(sc);
            else      keyb->handleKeyUp(sc);
        }
        return true;
    }

    return false;
}

void InputManager::tick()
{
    // Physical gamepad input
    auto drivePort = [&](int port, std::unique_ptr<Joystick>& joyPtr)
    {
        if (!joyPtr)
            return;

        SDL_Gamepad* pad = findPadByInstanceId(portPadId[port]);

        if (!pad)
            return;

        updateJoystickFromGamepad(pad, joyPtr.get());
    };

    if (joystick1Attached)
        drivePort(1, joy1);

    if (joystick2Attached)
        drivePort(2, joy2);

    // Paddle keyboard input
    if (paddles1 || paddles2)
    {
        const bool* keys = SDL_GetKeyboardState(nullptr);

        if (paddlesAttached[0] && paddles1)
            updatePaddlesFromKeyboard(paddles1.get(), paddlesConfig[0], keys);

        if (paddlesAttached[1] && paddles2)
            updatePaddlesFromKeyboard(paddles2.get(), paddlesConfig[1], keys);
    }
}

void InputManager::resetInputState()
{
    if (keyb)
        keyb->resetKeyboard();

    controlPort1.reset();
    controlPort2.reset();

    // Reset light pen input sources.
    lightPenHostPressed = false;
    lightPenMonitorPressed = false;

    syncLightPenPressed();

    // Reset fractional mouse movement.
    mouseDeltaX = 0.0f;
    mouseDeltaY = 0.0f;
}

void InputManager::clearHostMouseState()
{
    releaseMouseButtons();

    mouseDeltaX = 0.0f;
    mouseDeltaY = 0.0f;
}

void InputManager::setMouseAttached(int port, bool flag)
{
    if (port != 1 && port != 2)
        return;

    auto& mouse = (port == 1) ? mouse1 : mouse2;
    auto& controlPort = (port == 1) ? controlPort1 : controlPort2;

    if (flag)
    {
        // Disconnect other devices from this port.
        setJoystickAttached(port, false);
        setLightPenAttached(port, false);
        setPaddlesAttached(port - 1, false);

        // Create the mouse if necessary.
        if (!mouse)
            mouse = std::make_unique<Mouse1351>(port);

        // Connect to the physical control port.
        controlPort.attachDevice(mouse.get());

        // Route host mouse input to this device.
        setActiveMousePort(port);
    }
    else
    {
        const bool wasActive = (activeMousePort == port);

        if (wasActive)
            setActiveMousePort(0);

        // Disconnect before destroying the device.
        if (mouse && controlPort.getDevice() == mouse.get())
            controlPort.detachDevice();

        mouse.reset();

        // Route host input to the remaining mouse.
        if (wasActive)
        {
            if (mouse1)
                setActiveMousePort(1);
            else if (mouse2)
                setActiveMousePort(2);
        }
    }
}

void InputManager::setJoystickAttached(int port, bool flag)
{
    if (port != 1 && port != 2)
        return;

    auto& joystick = (port == 1) ? joy1 : joy2;
    auto& attached = (port == 1) ? joystick1Attached : joystick2Attached;
    auto& controlPort = (port == 1) ? controlPort1 : controlPort2;

    if (flag)
    {
        // Disconnect other devices from this port.
        setPaddlesAttached(port - 1, false);
        setLightPenAttached(port, false);
        setMouseAttached(port, false);

        if (!joystick)
            joystick = std::make_unique<Joystick>(port);

        controlPort.attachDevice(joystick.get());

        attached = true;
    }
    else
    {
        if (joystick && controlPort.getDevice() == joystick.get())
            controlPort.detachDevice();

        joystick.reset();
        attached = false;

        clearPortPad(port);
    }
}

void InputManager::setJoystickConfig(int port, const JoystickMapping& cfg)
{
    if (port != 1 && port != 2)
        return;

    joyMap[port].clear();
    joyMap[port] = {
        { cfg.up,    Joystick::direction::up },
        { cfg.down,  Joystick::direction::down },
        { cfg.left,  Joystick::direction::left },
        { cfg.right, Joystick::direction::right },
        { cfg.fire,  Joystick::direction::button }
    };

    if (port == 1) joy1Config = cfg;
    else           joy2Config = cfg;
}

void InputManager::setLightPenAttached(int port, bool flag)
{
    if (port != 1)
        return;

    if (flag)
    {
        // Disconnect other devices from this port.
        setJoystickAttached(port, false);
        setMouseAttached(port, false);
        setPaddlesAttached(port - 1, false);

        if (!lightPen)
        {
            lightPen = std::make_unique<LightPen>(port);

            lightPenHostPressed = false;
            lightPenMonitorPressed = false;
        }

        controlPort1.attachDevice(lightPen.get());

        lightPenAttached = true;

        syncLightPenPressed();
    }
    else
    {
        if (lightPen && controlPort1.getDevice() == lightPen.get())
            controlPort1.detachDevice();

        lightPen.reset();

        lightPenAttached = false;
        lightPenHostPressed = false;
        lightPenMonitorPressed = false;
    }
}

void InputManager::updateLightPenRaster(uint16_t x, uint16_t y)
{
    if (lightPen)
        lightPen->updateRaster(x, y);
}

void InputManager::setLightPenPosition(uint16_t x, uint16_t y)
{
    if (lightPen)
        lightPen->setPosition(x, y);
}

void InputManager::setLightPenPressed(bool pressed)
{
    lightPenHostPressed = lightPen && pressed;

    syncLightPenPressed();
}

void InputManager::setLightPenMonitorPressed(bool pressed)
{
    lightPenMonitorPressed = lightPen && pressed;

    syncLightPenPressed();
}

void InputManager::syncLightPenPressed()
{
    if (lightPen)
        lightPen->setPressed(lightPenHostPressed || lightPenMonitorPressed);
}

void InputManager::setPaddlesAttached(int port, bool flag)
{
    // Preserve existing zero-based paddle port API.
    if (port < 0 || port >= 2)
        return;

    const int physicalPort = port + 1;

    auto& paddles = (port == 0) ? paddles1 : paddles2;
    auto& controlPort = (port == 0) ? controlPort1 : controlPort2;

    if (flag)
    {
        // Disconnect other devices from this port.
        setJoystickAttached(physicalPort, false);
        setLightPenAttached(physicalPort, false);
        setMouseAttached(physicalPort, false);

        if (!paddles)
            paddles = std::make_unique<Paddles>(physicalPort);

        controlPort.attachDevice(paddles.get());

        paddlesAttached[port] = true;
    }
    else
    {
        if (paddles && controlPort.getDevice() == paddles.get())
            controlPort.detachDevice();

        paddles.reset();

        paddlesAttached[port] = false;
    }
}

void InputManager::setPaddlesConfig(int port, const PaddlesMapping& cfg)
{
    if (port < 0 || port >= 2)
        return;

    paddlesMap[port].clear();

    paddlesMap[port] =
    {
        { cfg.decreaseX, Paddles::Action::DecreaseX },
        { cfg.increaseX, Paddles::Action::IncreaseX },
        { cfg.decreaseY, Paddles::Action::DecreaseY },
        { cfg.increaseY, Paddles::Action::IncreaseY },
        { cfg.buttonX,   Paddles::Action::ButtonX },
        { cfg.buttonY,   Paddles::Action::ButtonY }
    };

    paddlesConfig[port] = cfg;
}

void InputManager::updateJoystickFromGamepad(SDL_Gamepad* pad, Joystick* joy)
{
    if (!pad || !joy) return;

    uint8_t state = 0xFF;

    bool up    = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP);
    bool down  = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    bool left  = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    bool right = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);

    int16_t lx = deadzone(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX));
    int16_t ly = deadzone(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY));

    if (ly < 0) up = true;
    if (ly > 0) down = true;
    if (lx < 0) left = true;
    if (lx > 0) right = true;

    bool fire =
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);

    const int lt = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    const int rt = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    if (lt > 8000 || rt > 8000) fire = true;

    if (up)    state &= ~Joystick::direction::up;
    if (down)  state &= ~Joystick::direction::down;
    if (left)  state &= ~Joystick::direction::left;
    if (right) state &= ~Joystick::direction::right;
    if (fire)  state &= ~Joystick::direction::button;

    joy->setState(state);
}

SDL_JoystickID InputManager::getInstanceId(SDL_Gamepad* pad)
{
    if (!pad)
        return 0;

    return SDL_GetGamepadID(pad);
}

SDL_Gamepad* InputManager::findPadByInstanceId(SDL_JoystickID id)
{
    if (id == 0) return nullptr;
    if (pad1 && getInstanceId(pad1) == id) return pad1;
    if (pad2 && getInstanceId(pad2) == id) return pad2;
    return nullptr;
}

void InputManager::assignPadToPort(SDL_Gamepad* pad, int port)
{
    if (!pad) return;
    if (port != 1 && port != 2) return;

    setJoystickAttached(port, true);

    portPadId[port] = getInstanceId(pad);
}

void InputManager::unassignPadFromPorts(SDL_JoystickID id)
{
    if (id == 0)
        return;

    for (int port = 1; port <= 2; ++port)
    {
        if (portPadId[port] == id)
        {
            portPadId[port] = 0;

            auto& joystick = (port == 1) ? joy1 : joy2;

            if (joystick)
                joystick->reset();
        }
    }
}

void InputManager::clearPortPad(int port)
{
    if (port != 1 && port != 2) return;
    portPadId[port] = 0;
}

void InputManager::swapPortPads()
{
    std::swap(portPadId[1], portPadId[2]);
}

void InputManager::onGamepadAdded(SDL_JoystickID instanceId)
{
    if (!SDL_IsGamepad(instanceId))
        return;

    SDL_Gamepad* gamepad = SDL_OpenGamepad(instanceId);

    if (!gamepad)
    {
        SDL_LogError(SDL_LOG_CATEGORY_INPUT, "Unable to open gamepad: %s", SDL_GetError());
        return;
    }

    if (!pad1)
        pad1 = gamepad;
    else if (!pad2)
        pad2 = gamepad;
    else
    {
        SDL_CloseGamepad(gamepad);
        return;
    }

    if (gamepad == pad1 && portPadId[2] == 0 && !isMouse2Attached() && !isPaddles2Attached())
        assignPadToPort(pad1, 2);
    else if (gamepad == pad2 && portPadId[1] == 0 && !isLightPenAttached() && !isMouse1Attached() && !isPaddles1Attached())
        assignPadToPort(pad2, 1);
}

void InputManager::onGamepadRemoved(SDL_JoystickID instanceId)
{
    // Unassign from ports
    unassignPadFromPorts(instanceId);

    // Close pad slot if it matches
    if (pad1 && getInstanceId(pad1) == instanceId) { SDL_CloseGamepad(pad1); pad1 = nullptr; }
    if (pad2 && getInstanceId(pad2) == instanceId) { SDL_CloseGamepad(pad2); pad2 = nullptr; }
}

void InputManager::updatePaddlesFromKeyboard(Paddles* paddles, const PaddlesMapping& cfg, const bool* keys)
{
    if (!paddles || !keys)
        return;

    int x = paddles->getX();
    int y = paddles->getY();

    constexpr int paddleStep = 2;

    if (keys[cfg.decreaseX])
        x -= paddleStep;

    if (keys[cfg.increaseX])
        x += paddleStep;

    if (keys[cfg.decreaseY])
        y -= paddleStep;

    if (keys[cfg.increaseY])
        y += paddleStep;

    x = std::clamp(x, 0, 255);
    y = std::clamp(y, 0, 255);

    paddles->setX(static_cast<uint8_t>(x));
    paddles->setY(static_cast<uint8_t>(y));

    paddles->setButtonX(keys[cfg.buttonX]);
    paddles->setButtonY(keys[cfg.buttonY]);
}

Mouse1351* InputManager::getActiveMouse() const
{
    switch (activeMousePort)
    {
        case 1:
            return mouse1.get();

        case 2:
            return mouse2.get();

        default:
            return nullptr;
    }
}

void InputManager::releaseMouseButtons()
{
    if (mouse1)
    {
        mouse1->setLeftButton(false);
        mouse1->setRightButton(false);
    }

    if (mouse2)
    {
        mouse2->setLeftButton(false);
        mouse2->setRightButton(false);
    }

    // Release host input without affecting monitor input.
    setLightPenPressed(false);
}

void InputManager::setActiveMousePort(int port)
{
    if (port < 0 || port > 2)
        return;

    if (port == 1 && !mouse1)
        return;

    if (port == 2 && !mouse2)
        return;

    if (activeMousePort == port)
        return;

    releaseMouseButtons();

    mouseDeltaX = 0.0f;
    mouseDeltaY = 0.0f;

    activeMousePort = port;
}

void InputManager::setMouseSensitivity(float sensitivity)
{
    if (!std::isfinite(sensitivity))
        return;

    mouseSensitivity = std::clamp(sensitivity, 0.1f, 5.0f);
}

bool InputManager::handleMouseEvent(const SDL_Event& ev)
{
    Mouse1351* mouse = getActiveMouse();

    if (!mouse)
        return false;

    switch (ev.type)
    {
        case SDL_EVENT_MOUSE_MOTION:
        {
            // Accumulate relative mouse movement.
            mouseDeltaX += ev.motion.xrel * mouseSensitivity;
            mouseDeltaY += ev.motion.yrel * mouseSensitivity;

            // Extract whole movement counts.
            const int dx = static_cast<int>(mouseDeltaX);
            const int dy = static_cast<int>(mouseDeltaY);

            // Preserve fractional movement.
            mouseDeltaX -= static_cast<float>(dx);
            mouseDeltaY -= static_cast<float>(dy);

            if (dx != 0 || dy != 0)
                mouse->move(dx, dy);

            return true;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        {
            const bool pressed = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;

            switch (ev.button.button)
            {
                case SDL_BUTTON_LEFT:
                    mouse->setLeftButton(pressed);
                    return true;

                case SDL_BUTTON_RIGHT:
                    mouse->setRightButton(pressed);
                    return true;

                default:
                    return false;
            }
        }

        default:
            return false;
    }
}

std::string InputManager::dumpMouseState(int port) const
{
    if (port < 0 || port > 2)
        return "Invalid mouse port. Expected 0, 1 or 2.\n";

    std::ostringstream oss;

    oss << "Commodore 1351 Mouse\n";
    oss << "------------------------------\n";

    // Host mouse configuration
    oss << "Active Host Port:  ";

    if (activeMousePort == 0)
        oss << "Disabled\n";
    else
        oss << activeMousePort << "\n";

    oss << std::fixed << std::setprecision(2);

    oss << "Sensitivity:       "
        << mouseSensitivity << "x\n";

    // Fractional movement diagnostics
    oss << std::setprecision(4);

    oss << "Fractional X:      "
        << mouseDeltaX << "\n";

    oss << "Fractional Y:      "
        << mouseDeltaY << "\n";

    auto dumpPort = [&](int portNum)
    {
        const Mouse1351* mouse = (portNum == 1) ? mouse1.get() : mouse2.get();
        const ControlPort& controlPort = (portNum == 1) ? controlPort1 : controlPort2;

        oss << "\nControl Port "
            << portNum << ":\n";

        oss << "------------------------------\n";

        if (!mouse)
        {
            oss << "  Mouse Attached:  No\n";

            // Identify the currently attached peripheral.
            oss << "  Current Device:  ";

            switch (controlPort.getDeviceType())
            {
                case ControlPortDeviceType::None:
                    oss << "None\n";
                    break;

                case ControlPortDeviceType::Joystick:
                    oss << "Joystick\n";
                    break;

                case ControlPortDeviceType::LightPen:
                    oss << "Light Pen\n";
                    break;

                case ControlPortDeviceType::Paddles:
                    oss << "Paddles\n";
                    break;

                case ControlPortDeviceType::Mouse1351:
                    oss << "Commodore 1351\n";
                    break;

                default:
                    oss << "Unknown\n";
                    break;
            }

            return;
        }

        oss << mouse->dumpState();

        oss << "  Host Input:      "
            << (activeMousePort == portNum
                ? "Active"
                : "Inactive")
            << "\n";

        oss << "  Port Connected:  "
            << (controlPort.getDevice() == mouse
                ? "Yes"
                : "No")
            << "\n";
    };

    if (port == 0 || port == 1)
        dumpPort(1);

    if (port == 0 || port == 2)
        dumpPort(2);

    return oss.str();
}

void InputManager::saveControlPortState(StateWriter& wrtr, const ControlPort& controlPort) const
{
    const ControlPortDeviceType type = controlPort.getDeviceType();
    wrtr.writeU8(static_cast<uint8_t>(type));
    controlPort.saveDeviceState(wrtr);
}

bool InputManager::readControlPortState(StateReader& rdr, int port, std::unique_ptr<ControlPortDevice>& device)
{
    uint8_t savedType = 0;

    if (!rdr.readU8(savedType))
        return false;

    const auto type = static_cast<ControlPortDeviceType>(savedType);

    std::unique_ptr<ControlPortDevice> restoredDevice;

    switch (type)
    {
        case ControlPortDeviceType::None:
            device.reset();
            return true;

        case ControlPortDeviceType::Joystick:
            restoredDevice = std::make_unique<Joystick>(port);
            break;

        case ControlPortDeviceType::LightPen:
        {
            if (port != 1)
                return false;

            restoredDevice = std::make_unique<LightPen>(port);
            break;
        }

        case ControlPortDeviceType::Paddles:
            restoredDevice = std::make_unique<Paddles>(port);
            break;

        case ControlPortDeviceType::Mouse1351:
            restoredDevice = std::make_unique<Mouse1351>(port);
            break;

        default:
            // Unknown or unsupported peripheral.
            return false;
    }

    // Deserialize before attaching to the machine.
    if (!restoredDevice->loadState(rdr))
        return false;

    device = std::move(restoredDevice);

    return true;
}

void InputManager::restoreControlPortDevice(int port, std::unique_ptr<ControlPortDevice> device)
{
    if (port != 1 && port != 2)
        return;

    auto& controlPort = (port == 1) ? controlPort1 : controlPort2;
    auto& joystick = (port == 1) ? joy1 : joy2;
    auto& paddles = (port == 1) ? paddles1 : paddles2;
    auto& mouse = (port == 1) ? mouse1 : mouse2;
    auto& joystickAttached = (port == 1) ? joystick1Attached : joystick2Attached;

    // Disconnect before destroying existing devices.
    controlPort.detachDevice();

    clearPortPad(port);

    joystick.reset();
    paddles.reset();
    mouse.reset();

    joystickAttached = false;
    paddlesAttached[port - 1] = false;

    if (port == 1)
    {
        lightPen.reset();

        lightPenAttached = false;
        lightPenHostPressed = false;
        lightPenMonitorPressed = false;
    }

    // Nothing was attached in the saved state.
    if (!device)
        return;

    switch (device->getDeviceType())
    {
        case ControlPortDeviceType::Joystick:
        {
            joystick.reset(static_cast<Joystick*>(device.release()));
            controlPort.attachDevice(joystick.get());
            joystickAttached = true;
            break;
        }

        case ControlPortDeviceType::LightPen:
        {
            if (port != 1)
                return;

            lightPen.reset(static_cast<LightPen*>(device.release()));
            controlPort.attachDevice(lightPen.get());
            lightPenAttached = true;
            break;
        }

        case ControlPortDeviceType::Paddles:
        {
            paddles.reset(static_cast<Paddles*>(device.release()));
            controlPort.attachDevice(paddles.get());
            paddlesAttached[port - 1] = true;
            break;
        }

        case ControlPortDeviceType::Mouse1351:
        {
            mouse.reset(static_cast<Mouse1351*>(device.release()));
            controlPort.attachDevice(mouse.get());
            break;
        }

        default:
            break;
    }
}

std::string InputManager::dumpLightPenState() const
{
    std::ostringstream oss;

    oss << "Light Pen Status\n";
    oss << "-----------------------------\n";

    oss << "Attached:           "
        << (lightPenAttached ? "Yes" : "No") << "\n";

    if (!lightPen)
        return oss.str();

    oss << "Control Port:       "
        << lightPen->getPort() << "\n";

    oss << "Port Connected:     "
        << (controlPort1.getDevice() == lightPen.get()
            ? "Yes" : "No") << "\n";

    oss << "Pressed:            "
        << (lightPen->isPressed() ? "Yes" : "No") << "\n";

    oss << "Host Pressed:       "
        << (lightPenHostPressed ? "Yes" : "No") << "\n";

    oss << "Monitor Pressed:    "
        << (lightPenMonitorPressed ? "Yes" : "No") << "\n";

    oss << "Target Raster X:    "
        << lightPen->getTargetX() << "\n";

    oss << "Target Raster Y:    "
        << lightPen->getTargetY() << "\n";

    oss << "Digital State:      $"
        << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0')
        << static_cast<int>(lightPen->readDigital())
        << std::dec << std::setfill(' ') << "\n";

    oss << "Light Pen Signal:   "
        << (lightPen->isSignalHigh() ? "High" : "Low")
        << "\n";

    return oss.str();
}
