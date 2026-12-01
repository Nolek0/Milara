#include "game/FollowCamera.h"

#include "physics/PhysicsWorld.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace milara {

namespace {
constexpr float kTwoPi = 2.0f * 3.14159265f;
}

void FollowCamera::init(const Gameplay::Camera& settings, float yaw)
{
    settings_ = settings;
    yaw_ = yaw;
    pitch_ = settings.pitchStart;
    distance_ = settings.distance;
    recentering_ = false;
    placed_ = false;
}

void FollowCamera::turn(float x, float y, float seconds)
{
    if (x != 0.0f || y != 0.0f)
        recentering_ = false;
    yaw_ = std::remainder(yaw_ - x * settings_.yawSpeed * seconds, kTwoPi);
    pitch_ = std::clamp(pitch_ - y * settings_.pitchSpeed * seconds, settings_.pitchMin, settings_.pitchMax);
}

void FollowCamera::lookToward(float yaw, float seconds)
{
    yaw_ += std::remainder(yaw - yaw_, kTwoPi) * (1.0f - std::exp(-(driving_ ? 3.2f : 1.5f) * seconds));
}

void FollowCamera::update(const PhysicsWorld& world, glm::vec3 feet, float seconds)
{
    if (recentering_) {
        const float blend = 1.0f - std::exp(-9.0f * seconds);
        const float difference = std::remainder(wantedYaw_ - yaw_, kTwoPi);
        yaw_ += difference * blend;
        pitch_ += (settings_.pitchStart - pitch_) * blend;
        recentering_ = std::fabs(difference) > 0.01f;
    }

    // La hauteur est lissee pour que les marches ne secouent pas l'image.
    height_ = placed_ ? height_ + (feet.y - height_) * (1.0f - std::exp(-12.0f * seconds)) : feet.y;
    const glm::vec3 head(feet.x, height_ + (driving_ ? 0.45f + carHeight_ * 0.75f : settings_.targetHeight), feet.z);

    const glm::vec3 forward(std::cos(pitch_) * std::sin(yaw_), -std::sin(pitch_), std::cos(pitch_) * std::cos(yaw_));
    const glm::vec3 right(-std::cos(yaw_), 0, std::sin(yaw_));

    // D'abord le decalage vers l'epaule, puis le recul : chacun s'arrete au mur.
    const float back = driving_ ? 2.4f + carLength_ * 0.98f : settings_.distance;
    const glm::vec3 shoulder = head + right * (driving_ ? 0.0f : settings_.shoulder);
    pivot_ = head + (shoulder - head) * world.castSphere(head, shoulder, settings_.radius);
    const float free = world.castSphere(pivot_, pivot_ - forward * back, settings_.radius) * back;

    // Se rapproche tout de suite, s'eloigne en douceur.
    if (!placed_ || free < distance_)
        distance_ = free;
    else
        distance_ += (free - distance_) * (1.0f - std::exp(-settings_.returnSpeed * seconds));
    position_ = pivot_ - forward * distance_;
    placed_ = true;
}

View FollowCamera::view(float aspect) const
{
    const glm::vec3 forward(std::cos(pitch_) * std::sin(yaw_), -std::sin(pitch_), std::cos(pitch_) * std::cos(yaw_));
    View view;
    view.position = position_;
    view.forward = forward;
    view.projection = glm::perspective(glm::radians(settings_.fieldOfView), aspect, 0.12f, 1800.0f);
    view.view = glm::lookAt(position_, position_ + forward, glm::vec3(0, 1, 0));
    return view;
}

}
