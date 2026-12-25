// Gamepad input through SDL2's game controller API. Buttons are named by their Xbox positions.
#pragma once
#include <cmath>
#include <SDL.h>

constexpr auto PAD_LX = SDL_CONTROLLER_AXIS_LEFTX, PAD_RX = SDL_CONTROLLER_AXIS_RIGHTX,
               PAD_LT = SDL_CONTROLLER_AXIS_TRIGGERLEFT, PAD_RT = SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
constexpr auto PAD_A = SDL_CONTROLLER_BUTTON_A, PAD_X = SDL_CONTROLLER_BUTTON_X, PAD_Y = SDL_CONTROLLER_BUTTON_Y,
               PAD_BACK = SDL_CONTROLLER_BUTTON_BACK, PAD_START = SDL_CONTROLLER_BUTTON_START, PAD_LS = SDL_CONTROLLER_BUTTON_LEFTSTICK,
               PAD_LB = SDL_CONTROLLER_BUTTON_LEFTSHOULDER, PAD_RB = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;

struct Pad {
    SDL_GameController* dev = nullptr;
    int32_t id = -1;
    bool playstation = false;
    bool virtualOnly = false;  // for --padtest: ignore any real gamepad that is plugged in

    // Uses the first controller found; others are ignored until it is unplugged.
    void open(int index) {
        if (dev || (virtualOnly && !SDL_JoystickIsVirtual(index)) || !SDL_IsGameController(index) || !(dev = SDL_GameControllerOpen(index))) return;
        id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(dev));
        auto t = SDL_GameControllerGetType(dev);
        playstation = t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5;
    }
    void close() {
        if (dev) SDL_GameControllerClose(dev);
        dev = nullptr;
        id = -1;
    }
    bool button(SDL_GameControllerButton b) const { return dev && SDL_GameControllerGetButton(dev, b); }
    bool trigger(SDL_GameControllerAxis axis) const { return dev && SDL_GameControllerGetAxis(dev, axis) > 12000; }
    // Round dead zone, then rescaled so movement starts from zero. y is positive upwards.
    void stick(SDL_GameControllerAxis axisX, float& x, float& y) const {
        x = y = 0;
        if (!dev) return;
        float ax = SDL_GameControllerGetAxis(dev, axisX) / 32767.0f, ay = -SDL_GameControllerGetAxis(dev, SDL_GameControllerAxis(axisX + 1)) / 32767.0f;
        float l = std::sqrt(ax * ax + ay * ay);
        const float dead = 0.18f;
        if (l < dead) return;
        float k = std::fmin(1.0f, (l - dead) / (0.97f - dead)) / l;
        x = ax * k;
        y = ay * k;
    }
    void rumble(float strength, int ms) {
        if (dev) SDL_GameControllerRumble(dev, (uint16_t)(strength * 65535), (uint16_t)(strength * 40000), (uint32_t)ms);
    }
};
