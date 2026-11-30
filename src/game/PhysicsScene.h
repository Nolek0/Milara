#pragma once

#include "physics/PhysicsWorld.h"
#include "render/BoxRenderer.h"

#include <vector>

namespace milara {

class FrameStats;
class Input;
class Window;

// Scene de test de l'etape 2 : des caisses qui tombent et s'empilent.
class PhysicsScene {
public:
    bool init();
    void shutdown();
    void update(const Input& input, float seconds);
    void draw(const Window& window, const glm::vec3& sky);
    void drawOverlay(const Window& window, const FrameStats& stats, int targetFps) const;

    void reset();
    void addBoxes(int count);
    const PhysicsWorld& world() const { return world_; }

private:
    PhysicsWorld world_;
    BoxRenderer renderer_;
    std::vector<BoxInstance> boxes_;
    float yaw_ = 0.7f;
    float pitch_ = 0.38f;
    float distance_ = 24.0f;
    float averageMs_ = 0.0f;
    float worstMs_ = 0.0f;
    int created_ = 0;
};

}
