#include "game/Vehicle.h"

#include "physics/PhysicsWorld.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace milara {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kTop = 36.0f;     // m/s, 130 km/h
constexpr float kReverse = 8.0f;
constexpr float kWheelBase = 2.7f;
constexpr float kNose = 1.45f;    // du centre aux boules de collision
constexpr float kBall = 0.62f;
constexpr float kBallHeight = 0.95f;
}

void Vehicle::place(int which, const glm::vec3& where, float angle)
{
    model = which;
    position = where;
    yaw = angle;
    speed = steer_ = slide_ = pitch_ = roll_ = fall_ = crash = 0.0f;
}

glm::vec3 Vehicle::forward() const
{
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

glm::mat4 Vehicle::transform() const
{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, yaw - kPi * 0.5f, glm::vec3(0, 1, 0)); // le modele regarde vers x
    m = glm::rotate(m, pitch_, glm::vec3(0, 0, 1));
    return glm::rotate(m, roll_, glm::vec3(1, 0, 0));
}

float Vehicle::ground(const PhysicsWorld& world, const glm::vec3& at) const
{
    const glm::vec3 high = at + glm::vec3(0.0f, 1.1f, 0.0f);
    const glm::vec3 low = at - glm::vec3(0.0f, 2.5f, 0.0f);
    const float free = world.castSphere(high, low, 0.12f);
    return free < 1.0f ? glm::mix(high.y, low.y, free) - 0.12f : at.y - 2.0f;
}

void Vehicle::update(const PhysicsWorld& world, const Controls& controls, float seconds)
{
    // Moteur, freins, air.
    const float throttle = std::clamp(controls.throttle, -1.0f, 1.0f);
    if (throttle > 0.0f) {
        const float push = speed < 0.0f ? 14.0f : 8.2f * (1.0f - std::max(speed, 0.0f) / kTop);
        speed += throttle * push * seconds;
    } else if (throttle < 0.0f) {
        speed += throttle * (speed > 0.5f ? 15.0f : 5.5f) * seconds;
        speed = std::max(speed, -kReverse);
    }
    if (controls.handbrake)
        speed -= std::copysign(std::min(std::fabs(speed), 9.0f * seconds), speed);
    const float drag = (throttle == 0.0f ? 1.6f : 0.15f) + 0.0016f * speed * speed;
    speed -= std::copysign(std::min(std::fabs(speed), drag * seconds), speed);

    // Direction : braque moins a grande vitesse.
    const float most = glm::mix(0.58f, 0.10f, std::clamp(std::fabs(speed) / 30.0f, 0.0f, 1.0f));
    const float wanted = std::clamp(controls.steer, -1.0f, 1.0f) * most;
    steer_ += std::clamp(wanted - steer_, -2.6f * seconds, 2.6f * seconds);
    float rate = speed / kWheelBase * std::tan(steer_);
    const float grip = controls.handbrake ? 14.0f : 9.5f; // acceleration laterale possible
    if (std::fabs(rate * speed) > grip)
        rate = std::copysign(grip / std::max(std::fabs(speed), 0.1f), rate);
    if (controls.handbrake && std::fabs(speed) > 6.0f)
        slide_ += rate * speed * 0.55f * seconds;
    slide_ *= std::exp(-(controls.handbrake ? 1.4f : 5.0f) * seconds);

    // Tourne, sauf si un bout de la voiture entrerait dans un mur.
    const float turned = yaw - rate * seconds;
    const glm::vec3 up(0.0f, kBallHeight, 0.0f);
    const glm::vec3 nose(std::sin(turned) * kNose, 0.0f, std::cos(turned) * kNose);
    if (world.castAll(position + up, position + up + nose, kBall) >= 1.0f && world.castAll(position + up, position + up - nose, kBall) >= 1.0f)
        yaw = std::remainder(turned, 2.0f * kPi);
    else
        speed *= std::exp(-3.0f * seconds);

    // Avance ; contre un obstacle, glisse le long ou s'arrete.
    const glm::vec3 ahead = forward();
    const glm::vec3 right(-ahead.z, 0.0f, ahead.x);
    glm::vec3 step = (ahead * speed + right * slide_) * seconds;
    const auto free = [&](const glm::vec3& move) {
        float least = 1.0f;
        for (const float end : {kNose, -kNose}) {
            const glm::vec3 from = position + up + ahead * end;
            // Deja au contact (trottoir, autre voiture) : une boule plus petite, pour pouvoir repartir.
            const bool touching = world.castAll(from, from + glm::vec3(0, 0.01f, 0), kBall) < 1.0f;
            least = std::min(least, world.castAll(from, from + move, touching ? 0.30f : kBall));
        }
        return least;
    };
    const float length = glm::length(step);
    if (length > 1e-5f) {
        const float open = free(step);
        if (open < 1.0f) {
            crash = std::max(crash, std::fabs(speed));
            bool slid = false;
            for (const float turn : {0.45f, -0.45f, 0.9f, -0.9f}) {
                const float c = std::cos(turn);
                const float s = std::sin(turn);
                const glm::vec3 side(step.x * c + step.z * s, 0.0f, -step.x * s + step.z * c);
                if (free(side * 0.8f) >= 1.0f) {
                    step = side * 0.8f * c;
                    yaw += turn * std::min(1.0f, 4.0f * seconds) * (speed > 0.0f ? 1.0f : -1.0f);
                    speed *= std::exp(-(1.5f + 4.0f * std::fabs(turn)) * seconds) * (std::fabs(turn) > 0.6f ? 0.94f : 0.985f);
                    slid = true;
                    break;
                }
            }
            if (!slid) {
                step *= std::max(open - 0.05f, 0.0f);
                speed *= -0.18f;
                slide_ = 0.0f;
            }
        }
        position += step;
    }

    // Colle au sol, avec la pente.
    const float front = ground(world, position + ahead * 1.3f);
    const float rear = ground(world, position - ahead * 1.3f);
    const float left = ground(world, position - right * 0.7f);
    const float other = ground(world, position + right * 0.7f);
    const float height = (front + rear) * 0.5f;
    if (position.y > height + 0.25f) { // en l'air
        fall_ += 9.8f * seconds;
        position.y = std::max(position.y - fall_ * seconds, height);
    } else {
        fall_ = 0.0f;
        position.y += (height - position.y) * (1.0f - std::exp(-14.0f * seconds));
    }
    const float blend = 1.0f - std::exp(-9.0f * seconds);
    const float lean = std::clamp(-rate * speed * 0.006f, -0.06f, 0.06f);
    pitch_ += (std::clamp(std::atan2(front - rear, 2.6f), -0.4f, 0.4f) - pitch_) * blend;
    roll_ += (std::clamp(std::atan2(left - other, 1.4f), -0.3f, 0.3f) + lean - roll_) * blend;
}

}
