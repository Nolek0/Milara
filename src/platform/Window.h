#pragma once

#include <SDL.h>

#include <string>

namespace milara {

struct Settings;

class Window {
public:
    bool init(const Settings& settings);
    void shutdown();
    // Attend que l'ecran prete sa prochaine image, hors du temps de calcul.
    void acquire();
    void present();
    void setTargetFps(int fps);
    void updateSize(); // a appeler a chaque image

    SDL_Window* handle() const { return window_; }
    SDL_GLContext context() const { return context_; }
    int width() const { return width_; }
    int height() const { return height_; }
    const std::string& glVersion() const { return glVersion_; }
    const std::string& glRenderer() const { return glRenderer_; }

private:
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    std::string glVersion_ = "?";
    std::string glRenderer_ = "?";
};

}
