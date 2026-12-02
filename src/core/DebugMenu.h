#pragma once

struct ImFont;

namespace milara {

class Window;

// Texte et menus par-dessus le jeu.
class DebugMenu {
public:
    bool init(Window& window);
    void shutdown();
    bool beginFrame(); // false si indisponible
    void endFrame();
    static ImFont* title(); // police grasse des titres


private:
    bool ready_ = false;
    static ImFont* titleFont_;
};

}
