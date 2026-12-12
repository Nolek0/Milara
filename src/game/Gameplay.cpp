#include "game/Gameplay.h"

#include "core/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>

namespace milara {

bool Gameplay::load(const std::string& path)
{
    std::ifstream stream(path);
    if (!stream) {
        log::error("Reglages de jeu introuvables : %s", path.c_str());
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(stream);
        const nlohmann::json empty = nlohmann::json::object();
        Gameplay read;

        const nlohmann::json p = root.value("player", empty);
        const auto get = [](const nlohmann::json& from, const char* name, float& value, float low, float high) {
            value = std::clamp(from.value(name, value), low, high);
        };
        get(p, "radius", read.player.radius, 0.1f, 0.6f);
        get(p, "height", read.player.height, 1.3f, 2.3f);
        get(p, "walk_speed", read.player.walkSpeed, 0.5f, 10.0f);
        get(p, "jog_speed", read.player.jogSpeed, 0.5f, 12.0f);
        get(p, "sprint_speed", read.player.sprintSpeed, 0.5f, 15.0f);
        get(p, "jog_threshold", read.player.jogThreshold, 0.2f, 0.95f);
        get(p, "sprint_tap_time", read.player.sprintTapTime, 0.0f, 2.0f);
        get(p, "acceleration", read.player.acceleration, 1.0f, 200.0f);
        get(p, "braking", read.player.braking, 1.0f, 200.0f);
        get(p, "turn_speed", read.player.turnSpeed, 1.0f, 60.0f);

        const nlohmann::json c = root.value("camera", empty);
        get(c, "distance", read.camera.distance, 1.0f, 12.0f);
        get(c, "target_height", read.camera.targetHeight, 0.5f, 3.0f);
        get(c, "shoulder", read.camera.shoulder, -1.0f, 1.0f);
        get(c, "field_of_view", read.camera.fieldOfView, 35.0f, 100.0f);
        get(c, "yaw_speed", read.camera.yawSpeed, 0.2f, 10.0f);
        get(c, "pitch_speed", read.camera.pitchSpeed, 0.2f, 10.0f);
        get(c, "pitch_min", read.camera.pitchMin, -1.4f, 0.0f);
        get(c, "pitch_max", read.camera.pitchMax, 0.0f, 1.4f);
        get(c, "pitch_start", read.camera.pitchStart, read.camera.pitchMin, read.camera.pitchMax);
        get(c, "radius", read.camera.radius, 0.05f, 0.5f);
        get(c, "return_speed", read.camera.returnSpeed, 0.5f, 50.0f);

        const nlohmann::json v = root.value("voitures", empty);
        read.cars.jolt = v.value("physique_jolt", read.cars.jolt);

        *this = read;
        return true;
    } catch (const nlohmann::json::exception& e) {
        log::error("Reglages de jeu illisibles : %s", e.what());
        return false;
    }
}

}
