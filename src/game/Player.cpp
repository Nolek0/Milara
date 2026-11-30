#include "game/Player.h"

#include "physics/PhysicsWorld.h"

#include <algorithm>
#include <cmath>

namespace milara {

void Player::init(const Gameplay::Player& settings, float yaw)
{
    settings_ = settings;
    velocity_ = glm::vec3(0.0f);
    yaw_ = yaw;
}

void Player::update(PhysicsWorld& world, glm::vec2 stick, bool run, float cameraYaw, float seconds)
{
    const glm::vec3 forward(std::sin(cameraYaw), 0, std::cos(cameraYaw));
    const glm::vec3 right(-forward.z, 0, forward.x);
    const float strength = std::min(glm::length(stick), 1.0f);

    glm::vec3 wanted(0.0f);
    if (strength > 0.0f) {
        const glm::vec3 direction = glm::normalize(forward * stick.y + right * stick.x);
        wanted = direction * (run ? settings_.runSpeed : settings_.walkSpeed) * strength;

        const float target = std::atan2(direction.x, direction.z);
        const float difference = std::remainder(target - yaw_, 2.0f * 3.14159265f);
        yaw_ += difference * (1.0f - std::exp(-settings_.turnSpeed * seconds));
        yaw_ = std::remainder(yaw_, 2.0f * 3.14159265f);
    }

    const glm::vec3 change = wanted - velocity_;
    const float distance = glm::length(change);
    const float rate = strength > 0.0f ? settings_.acceleration : settings_.braking;
    if (distance > rate * seconds)
        velocity_ += change / distance * rate * seconds;
    else
        velocity_ = wanted;
    world.setCharacterVelocity(velocity_);
}

}
