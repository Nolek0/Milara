#pragma once

namespace milara {

class Window;

// Texte et menus par-dessus le jeu.
class DebugMenu {
public:
    bool init(Window& window);
    void shutdown();
    bool beginFrame(); // false si indisponible
    void endFrame();

private:
    bool ready_ = false;
};

}
