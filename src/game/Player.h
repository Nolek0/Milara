#pragma once

#include "game/Gameplay.h"

#include <glm/glm.hpp>

namespace milara {

class PhysicsWorld;

// Luca : vitesse et direction. Les collisions sont dans PhysicsWorld.
class Player {
public:
    void init(const Gameplay::Player& settings, float yaw);

    // stick : x a droite, y vers l'avant, par rapport a la camera.
    void update(PhysicsWorld& world, glm::vec2 stick, bool run, float cameraYaw, float seconds);

    float yaw() const { return yaw_; }
    float speed() const { return glm::length(velocity_); }

private:
    Gameplay::Player settings_;
    glm::vec3 velocity_{0.0f};
    float yaw_ = 0.0f; // 0 = vers z positif
};

}
