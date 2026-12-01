#pragma once

#include "game/Gameplay.h"
#include "render/SceneRenderer.h"

namespace milara {

class PhysicsWorld;

// Camera derriere Luca, qui se rapproche au lieu de traverser les murs.
class FollowCamera {
public:
    void init(const Gameplay::Camera& settings, float yaw);
    void turn(float x, float y, float seconds); // stick droit
    void lookToward(float yaw, float seconds); // suit doucement une direction
    void recenter(float yaw) { recentering_ = true; wantedYaw_ = yaw; }
    void update(const PhysicsWorld& world, glm::vec3 feet, float seconds);

    void drive(bool on, float length = 4.4f, float height = 1.4f) { driving_ = on; carLength_ = length; carHeight_ = height; }
    float yaw() const { return yaw_; }
    float distance() const { return distance_; }
    View view(float aspect) const;

private:
    Gameplay::Camera settings_;
    glm::vec3 pivot_{0.0f};
    glm::vec3 position_{0.0f};
    float height_ = 0.0f;
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    float distance_ = 0.0f;
    float wantedYaw_ = 0.0f;
    bool recentering_ = false;
    bool placed_ = false;
    bool driving_ = false;
    float carLength_ = 4.4f;
    float carHeight_ = 1.4f;
};

}
