#pragma once

#include "render/Graphics.h"

#include <string>
#include <vector>

namespace milara {

class Input;
class Window;

enum class MenuAction { None, Close, Calibration, Benchmark, Quit };

// Menu de debug : chaque effet se coupe ici.
class OptionsMenu {
public:
    MenuAction update(const Input& input, Graphics& graphics, int& targetFps, bool& overlay);
    void draw(const Window& window, const Graphics& graphics, int targetFps, bool overlay) const;

private:
    int selected_ = 0;
};

// Panneau de texte centre (bilan de la mesure).
void drawPanel(const Window& window, const char* title, const std::vector<std::string>& lines,
    const char* help, bool good);

}
