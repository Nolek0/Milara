#pragma once

#include "game/FollowCamera.h"
#include "game/Gameplay.h"
#include "game/Level.h"
#include "game/Player.h"
#include "physics/PhysicsWorld.h"
#include "render/SceneRenderer.h"

#include <vector>

namespace milara {

class FrameStats;
class Input;
class Window;

// Luca dans la rue de test.
class StreetScene {
public:
    bool init(const Gameplay& gameplay);
    void shutdown();
    void update(const Input& input, float seconds);
    void draw(const Window& window);
    void drawOverlay(const Window& window, const FrameStats& stats, int targetFps) const;

private:
    PhysicsWorld world_;
    Level level_;
    Player player_;
    FollowCamera camera_;
    SceneRenderer renderer_;
    std::vector<BoxInstance> boxes_;
    std::vector<BoxInstance> characters_;
    float physicsMs_ = 0.0f;
};

}
