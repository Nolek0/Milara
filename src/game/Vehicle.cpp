#include "game/Vehicle.h"

#include "game/VehicleSet.h"
#include "physics/PhysicsWorld.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace milara {

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kGears = 6;
// Part de la vitesse maximale atteinte en bout de chaque rapport.
constexpr float kGearTop[kGears] = {0.20f, 0.34f, 0.50f, 0.67f, 0.84f, 1.02f};

float smooth(float rate, float seconds)
{
    return 1.0f - std::exp(-rate * seconds);
}

unsigned nextSerial = 0;

}

CarSpec vehicleSpec(const VehicleType& t)
{
    CarSpec spec;
    spec.low = t.low;
    spec.high = t.high;
    for (const VehicleType::Wheel& w : t.wheels)
        spec.wheels.push_back({w.at, w.front});
    spec.wheelRadius = t.wheelRadius;
    spec.wheelWidth = t.wheelWidth;
    spec.mass = t.mass;
    spec.power = t.power;
    spec.top = t.top;
    spec.grip = t.grip;
    spec.drive = t.drive;
    spec.idle = t.idle;
    spec.redline = t.redline;
    spec.truck = t.truck;
    spec.race = t.race;
    return spec;
}

bool Vehicle::jolt = true;

void addDent(std::vector<Dent>& dents, const glm::mat4& toModel, const glm::vec3& point, const glm::vec3& inward, float force)
{
    if (force < 2.5f)
        return; // simple frottement
    const glm::vec3 at(toModel * glm::vec4(point, 1.0f));
    glm::vec3 in = glm::mat3(toModel) * inward;
    in.y *= 0.3f; // la tole s'enfonce surtout de cote ou de face
    if (glm::length(in) < 1e-3f)
        return;
    in = glm::normalize(in);
    const float depth = std::min(0.012f * (force - 2.0f), 0.30f);  // 10 m/s : ~10 cm
    const float radius = std::clamp(0.30f + 0.035f * force, 0.35f, 1.0f);
    for (Dent& d : dents) { // au meme endroit : la bosse se creuse et s'etend
        if (glm::length(d.at - at) < d.radius * 0.6f) {
            const float now = glm::length(d.push);
            const float deeper = std::min(now + depth * 0.7f, 0.45f);
            d.push = glm::normalize(d.push + in * depth) * deeper;
            d.radius = std::min(std::max(d.radius, radius) + 0.05f, 1.15f);
            return;
        }
    }
    if (dents.size() >= 8) { // la plus petite laisse sa place
        auto least = std::min_element(dents.begin(), dents.end(), [](const Dent& a, const Dent& b) { return glm::length(a.push) < glm::length(b.push); });
        if (glm::length(least->push) > depth)
            return;
        *least = {at, in * depth, radius};
        return;
    }
    dents.push_back({at, in * depth, radius});
}

void Vehicle::hit(const glm::vec3& point, const glm::vec3& inward, float force)
{
    addDent(dents, glm::inverse(transform()), point, inward, force);
    if (force < 9.0f || !type)
        return;
    // Gros choc : une portiere, le capot ou le coffre tout pres reste entrouvert, fausse.
    const glm::vec3 at(glm::inverse(transform()) * glm::vec4(point, 1.0f));
    for (std::size_t i = 0; i < type->parts.size() && i < wanted.size(); ++i) {
        const VehicleType::Part& p = type->parts[i];
        if (p.hinged && glm::length(p.at - at) < 1.1f) {
            const float ajar = std::min(0.08f + 0.012f * force, 0.35f);
            wanted[i] = std::max(wanted[i], ajar);
        }
    }
}

void Vehicle::place(const VehicleType* kind, int which, const glm::vec3& where, float angle, const glm::vec3& paint)
{
    *this = Vehicle{};
    type = kind;
    index = which;
    position = where;
    yaw = angle;
    color = paint;
    doors.assign(kind->parts.size(), 0.0f);
    wanted.assign(kind->parts.size(), 0.0f);
    rpm = kind->idle;
    serial = ++nextSerial;
}

glm::vec3 Vehicle::forward() const
{
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

glm::mat4 Vehicle::ground() const
{
    if (physical_)
        return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(pose_);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, yaw - kPi * 0.5f, glm::vec3(0, 1, 0)); // le modele regarde vers x
    m = glm::rotate(m, pitch_, glm::vec3(0, 0, 1));
    return glm::rotate(m, roll_, glm::vec3(1, 0, 0));
}

glm::mat4 Vehicle::transform() const
{
    if (physical_)
        return ground(); // Jolt fait deja bouger la caisse sur ses ressorts
    glm::mat4 m = glm::translate(ground(), glm::vec3(0.0f, 0.35f, 0.0f));
    m = glm::rotate(m, leanPitch_, glm::vec3(0, 0, 1));
    m = glm::rotate(m, leanRoll_, glm::vec3(1, 0, 0));
    return glm::translate(m, glm::vec3(0.0f, -0.35f, 0.0f));
}

glm::vec3 Vehicle::world(const glm::vec3& local) const
{
    return glm::vec3(transform() * glm::vec4(local, 1.0f));
}

float Vehicle::floorAt(const PhysicsWorld& world, const glm::vec3& at) const
{
    const glm::vec3 high = at + glm::vec3(0.0f, 1.1f, 0.0f);
    const glm::vec3 low = at - glm::vec3(0.0f, 2.5f, 0.0f);
    const float free = world.castSphere(high, low, 0.12f);
    return free < 1.0f ? glm::mix(high.y, low.y, free) - 0.12f : at.y - 2.0f;
}

void Vehicle::moveDoors(float seconds)
{
    for (std::size_t i = 0; i < doors.size(); ++i)
        doors[i] += std::clamp(wanted[i] - doors[i], -2.4f * seconds, 2.2f * seconds);
}

void Vehicle::rest(const PhysicsWorld& world, float seconds)
{
    physical_ = false;
    moveDoors(seconds);
    running = false;
    load = skid = 0.0f;
    rpm = std::max(rpm - 2500.0f * seconds, 0.0f);
    steer += (0.0f - steer) * smooth(1.5f, seconds);
    if (std::fabs(speed) < 0.05f) {
        speed = 0.0f;
        if (!still_)
            settle(world, 0.0f, 0.0f, seconds);
        still_ = std::fabs(leanPitch_) + std::fabs(leanRoll_) + std::fabs(leanPitchSpeed_) < 0.002f;
        return;
    }
    const float was = speed;
    Controls none;
    updateOld(world, none, seconds);
    speed = std::copysign(std::max(std::fabs(speed) - 2.0f * seconds, 0.0f), was);
    running = false;
}

void Vehicle::update(PhysicsWorld& world, const Controls& controls, float seconds)
{
    if (jolt && type && type->wheels.size() >= 2)
        updateJolt(world, controls, seconds);
    else
        updateOld(world, controls, seconds);
}

void Vehicle::updateJolt(PhysicsWorld& world, const Controls& controls, float seconds)
{
    moveDoors(seconds);
    still_ = false;
    running = true;
    const VehicleType& t = *type;
    const float throttle = std::clamp(controls.throttle, -1.0f, 1.0f);

    // Nouvelle voiture, ou deplacee par le jeu (mission, teleportation) : on la (re)pose.
    if (world.carSerial() != serial || glm::length(position - lastPlace_) > 0.5f) {
        if (!physical_) { // elle sort du decor : la caisse garde sa pente
            pose_ = glm::angleAxis(yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
        }
        world.createCar(serial, vehicleSpec(t), position + glm::vec3(0.0f, 0.05f, 0.0f), yaw, forward() * speed);
        lastSpeed_ = speed;
        lastVelocity_ = forward() * speed;
        physical_ = true;
    }

    // Un choc compte par le jeu (voiture garee, poteau) a deja baisse la vitesse : Jolt suit.
    if (std::fabs(speed) + 0.05f < std::fabs(lastSpeed_) && std::fabs(lastSpeed_) > 0.1f) {
        const float keep = std::fabs(speed) / std::fabs(lastSpeed_);
        world.setCarVelocity(lastVelocity_ * glm::vec3(keep, 1.0f, keep));
    }

    // Direction : braque moins a grande vitesse, comme avant.
    const float fast = std::fabs(speed);
    const float most = (0.65f + 0.35f * road) * glm::mix(t.truck ? 0.62f : 0.60f, t.race ? 0.13f : 0.10f, std::clamp(fast / 32.0f, 0.0f, 1.0f));
    const float goal = std::clamp(controls.steer, -1.0f, 1.0f) * most;
    steer += std::clamp(goal - steer, -2.8f * seconds, 2.8f * seconds);

    float brake = 0.0f;
    if (std::fabs(throttle) < 0.01f && fast < 1.0f)
        brake = 0.3f; // a l'arret sans gaz : reste en place dans les pentes
    world.driveCar(throttle, steer / 0.65f, brake, controls.handbrake ? 1.0f : 0.0f, road);

    CarState s;
    if (!world.carState(s))
        return;
    position = s.position;
    pose_ = glm::quat(s.turn.w, s.turn.x, s.turn.y, s.turn.z);
    const glm::vec3 ahead = pose_ * glm::vec3(1, 0, 0);
    const glm::vec3 side = pose_ * glm::vec3(0, 0, 1);
    yaw = std::atan2(ahead.x, ahead.z);
    pitch_ = std::asin(std::clamp(ahead.y, -1.0f, 1.0f));
    roll_ = -std::asin(std::clamp(side.y, -1.0f, 1.0f));
    leanPitch_ = leanRoll_ = leanPitchSpeed_ = leanRollSpeed_ = 0.0f;
    fall_ = 0.0f;

    // Choc : la vitesse change plus vite que ne le peuvent les freins.
    const glm::vec3 change = s.velocity - lastVelocity_;
    const float sudden = glm::length(glm::vec3(change.x, 0.0f, change.z));
    if (sudden > std::max(seconds, 0.016f) * 16.0f)
        crash = std::max(crash, sudden * 1.6f);
    speed = s.speed;
    lastSpeed_ = speed;
    lastVelocity_ = s.velocity;
    lastPlace_ = position;

    braking = throttle < 0.0f && speed > 0.5f;
    load += ((throttle > 0.0f ? throttle : throttle < 0.0f && speed < 0.5f ? -throttle : 0.0f) - load) * smooth(9.0f, seconds);
    rpm += (std::clamp(s.rpm, t.idle, t.redline) - rpm) * smooth(12.0f, seconds);
    gear = std::max(1, std::abs(s.gear));
    spin = s.spin;
    driveSpin = s.driveSpin;
    skid += (std::clamp(std::max(s.skid, controls.handbrake && fast > 2.0f ? 0.7f : 0.0f), 0.0f, 1.0f) - skid) * smooth(10.0f, seconds);
}

void Vehicle::updateOld(const PhysicsWorld& world, const Controls& controls, float seconds)
{
    physical_ = false;
    moveDoors(seconds);
    still_ = false;
    running = true;
    const VehicleType& t = *type;
    const float throttle = std::clamp(controls.throttle, -1.0f, 1.0f);
    const float top = t.top;
    const float before = speed;

    // --- Moteur : puissance limitee par l'adherence des roues motrices ---
    const float share = t.drive == 2 ? 1.0f : t.drive == 1 ? 0.62f : 0.56f; // poids sur les roues motrices
    const float hold = (t.grip * road) * share;
    float spinning = 0.0f;
    shift_ = std::max(shift_ - seconds, 0.0f);
    if (throttle > 0.0f && speed > -0.5f) {
        const float engine = t.power * 1000.0f * 0.85f / (std::max(speed, 4.5f) * t.mass) * (shift_ > 0.0f ? 0.25f : 1.0f);
        const float pull = throttle * std::min(engine, t.truck ? 2.6f : 9.5f);
        spinning = std::clamp((pull - hold * 0.92f) / std::max(hold, 1.0f), 0.0f, 1.0f);
        speed += std::min(pull, hold) * seconds;
        if (speed > top)
            speed = std::max(speed - 6.0f * seconds, top);
    } else if (throttle > 0.0f) {
        speed += throttle * 13.0f * seconds;
    } else if (throttle < 0.0f) {
        speed += throttle * (speed > 0.5f ? std::min((t.grip * road) * 1.05f, 12.0f) : 4.5f) * seconds;
        speed = std::max(speed, t.truck ? -6.0f : -10.0f);
    }
    braking = throttle < 0.0f && before > 0.5f;
    if (controls.handbrake)
        speed -= std::copysign(std::min(std::fabs(speed), 7.5f * seconds), speed);
    const float drag = (throttle == 0.0f ? 1.1f : 0.12f) + 0.35f * t.power * 1000.0f / (t.mass * top * top * top) * speed * speed;
    speed -= std::copysign(std::min(std::fabs(speed), drag * seconds), speed);

    // --- Direction : braque moins a grande vitesse ---
    const float base = std::max(t.half().x * 1.25f, 1.8f);
    const float most = (0.65f + 0.35f * road) * glm::mix(t.truck ? 0.62f : 0.60f, t.race ? 0.13f : 0.10f, std::clamp(std::fabs(speed) / 32.0f, 0.0f, 1.0f));
    const float goal = std::clamp(controls.steer, -1.0f, 1.0f) * most;
    steer += std::clamp(goal - steer, -2.8f * seconds, 2.8f * seconds);
    float rate = speed / base * std::tan(steer);
    const float grip = controls.handbrake ? (t.grip * road) * 1.5f : (t.grip * road);
    float beyond = 0.0f;
    if (std::fabs(rate * speed) > grip) {
        beyond = std::clamp(std::fabs(rate * speed) / grip - 1.0f, 0.0f, 1.0f);
        rate = std::copysign(grip / std::max(std::fabs(speed), 0.1f), rate);
    }
    if (controls.handbrake && std::fabs(speed) > 6.0f)
        slide_ += rate * speed * 0.60f * seconds;
    if (t.drive == 1 && spinning > 0.05f && std::fabs(speed) > 3.0f) // propulsion : l'arriere part
        slide_ += rate * speed * spinning * 0.5f * seconds;
    slide_ *= std::exp(-(controls.handbrake ? 1.3f : 4.2f) * seconds);
    const float locked = controls.handbrake && std::fabs(speed) > 2.0f ? 0.8f : 0.0f;
    const float hard = throttle < -0.8f && speed > 8.0f ? 0.35f : 0.0f;
    skid += (std::clamp(std::max({spinning, beyond, locked, hard, std::fabs(slide_) * 0.28f}), 0.0f, 1.0f) - skid) * smooth(10.0f, seconds);

    // --- Tourne, sauf si un bout de la voiture entrerait dans un mur ---
    const float noseLength = std::max(t.half().x - 0.75f, 0.8f);
    const float ball = std::clamp(t.half().z * 0.72f, 0.5f, 0.95f);
    const glm::vec3 up(0.0f, std::max(0.95f, ball + 0.32f), 0.0f);
    const float turned = yaw - rate * seconds;
    const glm::vec3 center = position + forward() * t.middle().x;
    const glm::vec3 nose(std::sin(turned) * noseLength, 0.0f, std::cos(turned) * noseLength);
    if (rate == 0.0f || (world.castAll(center + up, center + up + nose, ball) >= 1.0f && world.castAll(center + up, center + up - nose, ball) >= 1.0f))
        yaw = std::remainder(turned, 2.0f * kPi);
    else
        speed *= std::exp(-3.0f * seconds);

    // --- Avance ; contre un obstacle, glisse le long ou s'arrete ---
    const glm::vec3 ahead = forward();
    const glm::vec3 right(-ahead.z, 0.0f, ahead.x);
    glm::vec3 step = (ahead * speed + right * slide_) * seconds;
    const auto free = [&](const glm::vec3& move) {
        float least = 1.0f;
        for (const float end : {noseLength, -noseLength}) {
            const glm::vec3 from = position + ahead * (t.middle().x + end) + up;
            // Deja au contact (trottoir, autre voiture) : une boule plus petite, pour pouvoir repartir.
            const bool touching = world.castAll(from, from + glm::vec3(0, 0.01f, 0), ball) < 1.0f;
            least = std::min(least, world.castAll(from, from + move, touching ? ball * 0.5f : ball));
        }
        return least;
    };
    if (glm::length(step) > 1e-5f) {
        const float clear = free(step);
        if (clear < 1.0f) {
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
                step *= std::max(clear - 0.05f, 0.0f);
                speed *= -0.16f;
                slide_ = 0.0f;
            }
        }
        position += step;
    }
    settle(world, rate, (speed - before) / std::max(seconds, 0.001f), seconds);

    // --- Boite et regime, pour le son et l'aiguille ---
    const float fast = std::fabs(speed);
    load += ((throttle > 0.0f ? throttle : 0.0f) - load) * smooth(9.0f, seconds);
    const float low = gear > 1 ? kGearTop[gear - 2] * top : 0.0f;
    const float high = kGearTop[gear - 1] * top;
    if (gear < kGears && fast > high * (0.80f + 0.18f * load) && shift_ <= 0.0f) {
        ++gear;
        shift_ = t.race ? 0.08f : 0.22f;
    } else if (gear > 1 && fast < low * 0.62f && shift_ <= 0.0f) {
        --gear;
        shift_ = 0.12f;
    }
    float target = t.idle + (t.redline - t.idle) * std::clamp(fast / (kGearTop[gear - 1] * top), 0.0f, 1.0f) * 0.98f;
    if (spinning > 0.05f)
        target = std::max(target, t.redline * (0.55f + 0.45f * spinning));
    if (controls.handbrake && throttle > 0.0f && fast < 3.0f) // sur place, frein serre
        target = std::max(target, t.redline * 0.85f);
    target = std::max(target, t.idle + load * t.redline * 0.12f);
    rpm += (target - rpm) * smooth(throttle > 0.0f ? 7.0f : 4.5f, seconds);

    spin -= speed * seconds / t.wheelRadius;
    const float slipping = spinning > 0.05f ? spinning * 14.0f : 0.0f;
    driveSpin = controls.handbrake && fast > 2.0f && t.drive != 0 ? driveSpin : driveSpin - (speed + slipping) * seconds / t.wheelRadius;
    if (controls.handbrake && throttle > 0.3f && fast < 3.0f && t.drive != 0) { // roues arriere qui patinent
        driveSpin -= 22.0f * seconds;
        skid = std::max(skid, 0.9f * throttle);
    }
}

// Colle au sol, avec la pente ; la caisse bouge sur ses ressorts.
void Vehicle::settle(const PhysicsWorld& world, float rate, float push, float seconds)
{
    const VehicleType& t = *type;
    const glm::vec3 ahead = forward();
    const glm::vec3 right(-ahead.z, 0.0f, ahead.x);
    const float far = std::max(t.half().x * 0.62f, 1.1f);
    const float wide = t.half().z * 0.8f;
    const float front = floorAt(world, position + ahead * far);
    const float rear = floorAt(world, position - ahead * far);
    const float left = floorAt(world, position - right * wide);
    const float other = floorAt(world, position + right * wide);
    const float height = (front + rear) * 0.5f;
    if (position.y > height + 0.25f) { // en l'air
        fall_ += 9.8f * seconds;
        position.y = std::max(position.y - fall_ * seconds, height);
    } else {
        if (fall_ > 2.0f)
            leanPitchSpeed_ -= fall_ * 0.25f;
        fall_ = 0.0f;
        position.y += (height - position.y) * smooth(14.0f, seconds);
    }
    const float blend = smooth(9.0f, seconds);
    pitch_ += (std::clamp(std::atan2(front - rear, far * 2.0f), -0.4f, 0.4f) - pitch_) * blend;
    roll_ += (std::clamp(std::atan2(left - other, wide * 2.0f), -0.3f, 0.3f) - roll_) * blend;

    const float soft = t.race ? 0.35f : t.truck ? 0.8f : 1.0f;
    const float wantPitch = std::clamp(push * 0.0042f * soft, -0.05f, 0.04f);
    const float wantRoll = std::clamp(-rate * speed * 0.0075f * soft, -0.075f, 0.075f);
    const float k = 90.0f;
    const float damp = 11.0f;
    const int steps = std::max(1, static_cast<int>(seconds / 0.017f + 0.5f));
    const float dt = seconds / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        leanPitchSpeed_ += ((wantPitch - leanPitch_) * k - leanPitchSpeed_ * damp) * dt;
        leanRollSpeed_ += ((wantRoll - leanRoll_) * k - leanRollSpeed_ * damp) * dt;
        leanPitch_ = std::clamp(leanPitch_ + leanPitchSpeed_ * dt, -0.09f, 0.09f);
        leanRoll_ = std::clamp(leanRoll_ + leanRollSpeed_ * dt, -0.12f, 0.12f);
    }
}

}
