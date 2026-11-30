#pragma once

#include "game/CityCollisions.h"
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

enum class Control {
    Player,    // le joueur dirige Luca
    Camera,    // menu ouvert : seul le stick droit agit
    Automatic, // trajet de mesure, toujours le meme
};

struct HudInfo {
    int targetFps = 30;
    float gpuMs = 0.0f;
    float scale = 1.0f;
};

// Luca dans la rue de test.
class StreetScene {
public:
    bool init(const Gameplay& gameplay);
    void shutdown();
    void restart(); // Luca et les caisses au depart
    void update(const Input& input, float seconds, Control control);
    void draw(const Window& window, const Graphics& graphics, float scale);
    void drawOverlay(const Window& window, const FrameStats& stats, const HudInfo& info) const;

private:
    void followPath(float seconds, glm::vec2& stick, bool& sprint);

    Gameplay gameplay_;
    PhysicsWorld world_;
    CityCollisions collisions_; // apres world_ : son fil s'arrete avant
    Level level_;
    Player player_;
    FollowCamera camera_;
    SceneRenderer renderer_;
    std::vector<BoxInstance> boxes_;
    std::vector<BoxInstance> characters_;
    std::size_t pathIndex_ = 0;
    float pathTime_ = 0.0f; // depuis le depart du trajet
    float pointTime_ = 0.0f; // sur le point en cours
    float physicsMs_ = 0.0f;
};

}
