#pragma once

#include "render/Graphics.h"

#include <string>

namespace milara {

// Valeurs par defaut, remplacees par assets/config/settings.json.
struct Settings {
    int windowWidth = 1280;
    int windowHeight = 720;
    int targetFps = 30; // 30 ou 60
    float clearColor[3] = {0.10f, 0.14f, 0.22f};
    float stickDeadzone = 0.18f;
    bool overlay = true;
    Graphics graphics;

    // En cas d'erreur, garde les valeurs par defaut et renvoie false.
    bool load(const std::string& path);
};

}
