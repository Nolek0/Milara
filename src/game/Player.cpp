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
    gait_ = Gait::Idle;
    sprintLeft_ = 0.0f;
}

void Player::update(PhysicsWorld& world, glm::vec2 stick, bool sprintHeld, float cameraYaw, float seconds, bool crouched)
{
    const glm::vec3 forward(std::sin(cameraYaw), 0, std::cos(cameraYaw));
    const glm::vec3 right(-forward.z, 0, forward.x);
    const float strength = std::min(glm::length(stick), 1.0f);

    sprintLeft_ = sprintHeld ? settings_.sprintTapTime : std::max(sprintLeft_ - seconds, 0.0f);

    // Marge autour du seuil pour ne pas hesiter entre marche et trot.
    const float threshold = settings_.jogThreshold - (gait_ >= Gait::Jog ? 0.08f : 0.0f);
    if (strength <= 0.0f)
        gait_ = Gait::Idle;
    else if (sprintHeld || sprintLeft_ > 0.0f)
        gait_ = Gait::Sprint;
    else
        gait_ = strength >= threshold ? Gait::Jog : Gait::Walk;

    float speed = 0.0f;
    if (gait_ == Gait::Sprint)
        speed = settings_.sprintSpeed;
    else if (gait_ == Gait::Jog)
        speed = settings_.jogSpeed;
    else if (gait_ == Gait::Walk)
        speed = settings_.walkSpeed * std::min(strength / 0.35f, 1.0f);

    if (crouched)
        speed = std::min(speed, 1.5f);

    glm::vec3 wanted(0.0f);
    if (strength > 0.0f) {
        const glm::vec3 direction = glm::normalize(forward * stick.y + right * stick.x);
        wanted = direction * speed;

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
