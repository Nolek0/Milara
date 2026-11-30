#pragma once

#include <SDL.h>

#include <array>
#include <cstddef>
#include <string>

namespace milara {

// Touches du jeu, nommees comme sur la Switch. Sur une manette Xbox, A et B
// sont les touches marquees A et B.
enum class Button {
    A, B, X, Y,
    Up, Down, Left, Right,
    L, R, ZL, ZR,
    LeftStick, RightStick,
    Plus, Minus,
    Count
};

struct Stick {
    float x = 0.0f; // droite positif
    float y = 0.0f; // haut positif
};

class Input {
public:
    void init(float deadzone);
    void shutdown();
    void handleEvent(const SDL_Event& event);
    void update(); // une fois par image, apres les evenements

    bool held(Button button) const { return held_[index(button)]; }
    bool pressed(Button button) const { return held(button) && !previous_[index(button)]; }
    Stick left() const { return left_; }
    Stick right() const { return right_; }

    // Valeurs sans zone morte, et ecart du stick au repos (0 = parfait).
    Stick rawLeft() const { return rawLeft_; }
    Stick rawRight() const { return rawRight_; }
    float driftLeft() const { return driftLeft_; }
    float driftRight() const { return driftRight_; }
    void resetDrift();
    void rumble();
    bool quitRequested() const;

    const std::string& deviceName() const { return deviceName_; }
    std::string heldNames() const;
    const char* helpText() const;

private:
    static constexpr std::size_t kCount = static_cast<std::size_t>(Button::Count);
    static std::size_t index(Button button) { return static_cast<std::size_t>(button); }

    void openFirstController();
    void closeController();
    Stick readRaw(SDL_GameControllerAxis x, SDL_GameControllerAxis y) const;
    Stick withDeadzone(Stick raw) const;

    SDL_GameController* controller_ = nullptr;
    std::array<bool, kCount> held_{};
    std::array<bool, kCount> previous_{};
    Stick left_;
    Stick right_;
    Stick rawLeft_;
    Stick rawRight_;
    float driftLeft_ = 0.0f;
    float driftRight_ = 0.0f;
    float deadzone_ = 0.18f;
    std::string deviceName_ = "aucune";
};

}
