#pragma once

namespace milara {

class Console;
class FrameStats;
class Input;
class Window;

// Ecran de calibration : materiel, taille de l'ecran, manette, FPS.
class Calibration {
public:
    void draw(const Window& window, const Console& console, const FrameStats& stats,
        const Input& input, int targetFps) const;
};

}
