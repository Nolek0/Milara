#include "platform/Input.h"

#include "core/Log.h"

#include <algorithm>
#include <cmath>

namespace milara {

namespace {

struct Mapping {
    SDL_GameControllerButton button;
    const char* name;
};

// SDL nomme les touches par position, comme sur une manette Xbox. La Switch
// inverse A/B et X/Y : on corrige pour suivre ce qui est ecrit sur la manette.
#ifdef __SWITCH__
constexpr SDL_GameControllerButton kA = SDL_CONTROLLER_BUTTON_B;
constexpr SDL_GameControllerButton kB = SDL_CONTROLLER_BUTTON_A;
constexpr SDL_GameControllerButton kX = SDL_CONTROLLER_BUTTON_Y;
constexpr SDL_GameControllerButton kY = SDL_CONTROLLER_BUTTON_X;
#else
constexpr SDL_GameControllerButton kA = SDL_CONTROLLER_BUTTON_A;
constexpr SDL_GameControllerButton kB = SDL_CONTROLLER_BUTTON_B;
constexpr SDL_GameControllerButton kX = SDL_CONTROLLER_BUTTON_X;
constexpr SDL_GameControllerButton kY = SDL_CONTROLLER_BUTTON_Y;
#endif

// Meme ordre que l'enum Button. ZL et ZR sont des gachettes, lues a part.
constexpr std::array<Mapping, static_cast<std::size_t>(Button::Count)> kMappings = {{
    {kA, "A"}, {kB, "B"}, {kX, "X"}, {kY, "Y"},
    {SDL_CONTROLLER_BUTTON_DPAD_UP, "Haut"},
    {SDL_CONTROLLER_BUTTON_DPAD_DOWN, "Bas"},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, "Gauche"},
    {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, "Droite"},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "L"},
    {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "R"},
    {SDL_CONTROLLER_BUTTON_INVALID, "ZL"},
    {SDL_CONTROLLER_BUTTON_INVALID, "ZR"},
    {SDL_CONTROLLER_BUTTON_LEFTSTICK, "StickG"},
    {SDL_CONTROLLER_BUTTON_RIGHTSTICK, "StickD"},
    {SDL_CONTROLLER_BUTTON_START, "+"},
    {SDL_CONTROLLER_BUTTON_BACK, "-"},
}};

constexpr Sint16 kTriggerThreshold = 12000;

}

void Input::init(float deadzone)
{
    deadzone_ = deadzone;
    openFirstController();
}

void Input::shutdown()
{
    closeController();
}

void Input::openFirstController()
{
    if (controller_)
        return;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (!SDL_IsGameController(i))
            continue;
        controller_ = SDL_GameControllerOpen(i);
        if (controller_) {
            const char* name = SDL_GameControllerName(controller_);
            deviceName_ = name ? name : "manette";
            log::info("Manette : %s", deviceName_.c_str());
            return;
        }
    }
}

void Input::closeController()
{
    if (controller_)
        SDL_GameControllerClose(controller_);
    controller_ = nullptr;
    deviceName_ = "aucune";
}

void Input::handleEvent(const SDL_Event& event)
{
    if (event.type == SDL_CONTROLLERDEVICEADDED) {
        openFirstController();
    } else if (event.type == SDL_CONTROLLERDEVICEREMOVED && controller_) {
        SDL_Joystick* joystick = SDL_GameControllerGetJoystick(controller_);
        if (SDL_JoystickInstanceID(joystick) == event.cdevice.which) {
            closeController();
            openFirstController();
        }
    }
}

Stick Input::readRaw(SDL_GameControllerAxis axisX, SDL_GameControllerAxis axisY) const
{
    if (!controller_)
        return {};
    const float x = static_cast<float>(SDL_GameControllerGetAxis(controller_, axisX)) / 32767.0f;
    const float y = -static_cast<float>(SDL_GameControllerGetAxis(controller_, axisY)) / 32767.0f;
    return {x, y};
}

Stick Input::withDeadzone(Stick raw) const
{
    const float length = std::sqrt(raw.x * raw.x + raw.y * raw.y);
    if (length <= deadzone_)
        return {};
    // Zone morte ronde : la vitesse part de zero au bord de la zone.
    const float scale = std::min((length - deadzone_) / (1.0f - deadzone_), 1.0f) / length;
    return {raw.x * scale, raw.y * scale};
}

// Mesure a faire sticks relaches.
void Input::resetDrift()
{
    driftLeft_ = std::sqrt(rawLeft_.x * rawLeft_.x + rawLeft_.y * rawLeft_.y);
    driftRight_ = std::sqrt(rawRight_.x * rawRight_.x + rawRight_.y * rawRight_.y);
    log::info("Sticks au repos : gauche %.3f, droit %.3f",
        static_cast<double>(driftLeft_), static_cast<double>(driftRight_));
}

void Input::rumble()
{
    if (controller_)
        SDL_GameControllerRumble(controller_, 0x8000, 0x8000, 300);
}

void Input::update()
{
    previous_ = held_;
    held_.fill(false);

    if (controller_) {
        for (std::size_t i = 0; i < kCount; ++i) {
            if (kMappings[i].button != SDL_CONTROLLER_BUTTON_INVALID)
                held_[i] = SDL_GameControllerGetButton(controller_, kMappings[i].button) != 0;
        }
        held_[index(Button::ZL)] =
            SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > kTriggerThreshold;
        held_[index(Button::ZR)] =
            SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > kTriggerThreshold;
    }
    rawLeft_ = readRaw(SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY);
    rawRight_ = readRaw(SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY);
    left_ = withDeadzone(rawLeft_);
    right_ = withDeadzone(rawRight_);

#ifndef __SWITCH__
    // Clavier, par position : ZQSD sur un clavier francais.
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    Stick move;
    move.x = static_cast<float>(keys[SDL_SCANCODE_D]) - static_cast<float>(keys[SDL_SCANCODE_A]);
    move.y = static_cast<float>(keys[SDL_SCANCODE_W]) - static_cast<float>(keys[SDL_SCANCODE_S]);
    const float length = std::sqrt(move.x * move.x + move.y * move.y);
    if (length > 0.0f)
    {
        const float strength = keys[SDL_SCANCODE_LCTRL] ? 0.45f : 1.0f;
        left_ = rawLeft_ = {move.x / length * strength, move.y / length * strength};
    }
    Stick look;
    look.x = static_cast<float>(keys[SDL_SCANCODE_RIGHT]) - static_cast<float>(keys[SDL_SCANCODE_LEFT]);
    look.y = static_cast<float>(keys[SDL_SCANCODE_UP]) - static_cast<float>(keys[SDL_SCANCODE_DOWN]);
    if (look.x != 0.0f || look.y != 0.0f)
        right_ = rawRight_ = look;
    const auto key = [&](SDL_Scancode code, Button button) {
        if (keys[code])
            held_[index(button)] = true;
    };
    key(SDL_SCANCODE_RETURN, Button::A);
    key(SDL_SCANCODE_BACKSPACE, Button::B);
    key(SDL_SCANCODE_UP, Button::Up);
    key(SDL_SCANCODE_DOWN, Button::Down);
    key(SDL_SCANCODE_LEFT, Button::Left);
    key(SDL_SCANCODE_RIGHT, Button::Right);
    key(SDL_SCANCODE_F1, Button::Plus);  // menu
    key(SDL_SCANCODE_M, Button::Minus);  // carte
    key(SDL_SCANCODE_TAB, Button::Minus);
    key(SDL_SCANCODE_PAGEUP, Button::ZR);   // zoom de la carte
    key(SDL_SCANCODE_PAGEDOWN, Button::ZL);
    key(SDL_SCANCODE_F2, Button::Y);
    key(SDL_SCANCODE_F3, Button::X);
    key(SDL_SCANCODE_E, Button::X);
    key(SDL_SCANCODE_H, Button::L);
    key(SDL_SCANCODE_V, Button::RightStick);
    key(SDL_SCANCODE_SPACE, Button::A);
    key(SDL_SCANCODE_F, Button::ZR);
    key(SDL_SCANCODE_LSHIFT, Button::B);
    key(SDL_SCANCODE_C, Button::RightStick);
#endif
}

bool Input::quitRequested() const
{
    return held(Button::Plus) && held(Button::Minus);
}

std::string Input::heldNames() const
{
    std::string names;
    for (std::size_t i = 0; i < kCount; ++i) {
        if (held_[i]) {
            if (!names.empty())
                names += ' ';
            names += kMappings[i].name;
        }
    }
    return names.empty() ? "-" : names;
}

const char* Input::helpText() const
{
#ifdef __SWITCH__
    return "Y : 30 / 60 FPS    X : vibration    B (sticks relâchés) : mesurer le repos    - : retour    + et - : quitter";
#else
    return "Y ou F2 : 30 / 60 FPS    X : vibration    B : mesurer le repos    F1 : retour    Échap : quitter";
#endif
}

}
