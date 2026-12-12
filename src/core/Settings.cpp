#include "core/Settings.h"

#include "core/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>

namespace milara {

bool Settings::load(const std::string& path)
{
    std::ifstream stream(path);
    if (!stream) {
        log::error("Reglages introuvables : %s", path.c_str());
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(stream);
        const nlohmann::json empty = nlohmann::json::object();
        Settings read;

        const nlohmann::json window = root.value("window", empty);
        read.windowWidth = std::clamp(window.value("width", read.windowWidth), 640, 3840);
        read.windowHeight = std::clamp(window.value("height", read.windowHeight), 360, 2160);
        read.targetFps = root.value("video", empty).value("target_fps", read.targetFps) >= 60 ? 60 : 30;
        if (root.contains("clear_color")) {
            for (std::size_t i = 0; i < 3; ++i)
                read.clearColor[i] = std::clamp(root["clear_color"].at(i).get<float>(), 0.0f, 1.0f);
        }
        read.stickDeadzone = std::clamp(
            root.value("input", empty).value("stick_deadzone", read.stickDeadzone), 0.0f, 0.9f);
        read.overlay = root.value("debug", empty).value("overlay", read.overlay);

        const nlohmann::json graphics = root.value("graphics", empty);
        read.graphics.shadows = graphics.value("shadows", read.graphics.shadows);
        read.graphics.bloom = graphics.value("bloom", read.graphics.bloom);
        read.graphics.grading = graphics.value("grading", read.graphics.grading);
        read.graphics.fog = graphics.value("fog", read.graphics.fog);
        read.graphics.view = std::clamp(graphics.value("distance_vue", read.graphics.view), 150.0f, 2000.0f);
        read.graphics.reflections = graphics.value("reflections", read.graphics.reflections);
        read.graphics.antialiasing = graphics.value("antialiasing", read.graphics.antialiasing);
        const int resolution = graphics.value("resolution", read.graphics.resolution);
        read.graphics.resolution = resolution <= 0 ? 0 : std::clamp(resolution, 50, 100);

        *this = read;
        return true;
    } catch (const nlohmann::json::exception& e) {
        log::error("Reglages illisibles (%s) : %s", path.c_str(), e.what());
        return false;
    }
}

}
