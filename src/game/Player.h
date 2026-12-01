#pragma once

#include "game/Gameplay.h"

#include <glm/glm.hpp>

namespace milara {

class PhysicsWorld;

enum class Gait { Idle, Walk, Jog, Sprint };

// Luca : vitesse et direction. Les collisions sont dans PhysicsWorld.
class Player {
public:
    void init(const Gameplay::Player& settings, float yaw);

    // stick : x a droite, y vers l'avant, par rapport a la camera.
    // Stick : marche. Bouton : trot, puis sprint s'il reste tenu.
    void update(PhysicsWorld& world, glm::vec2 stick, bool sprintHeld, float cameraYaw, float seconds, bool crouched = false);

    void face(float yaw) { yaw_ = yaw; }
    float yaw() const { return yaw_; }
    Gait gait() const { return gait_; }
    float speed() const { return glm::length(velocity_); }

private:
    Gameplay::Player settings_;
    glm::vec3 velocity_{0.0f};
    Gait gait_ = Gait::Idle;
    float sprintLeft_ = 0.0f;
    float running_ = 0.0f; // temps passe a courir
    float yaw_ = 0.0f; // 0 = vers z positif
};

}
