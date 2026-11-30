#pragma once

#include "physics/PhysicsWorld.h"
#include "render/Shader.h"

#include <vector>

namespace milara {

// Dessine toutes les boites en un seul appel.
class BoxRenderer {
public:
    bool init();
    void shutdown();
    void draw(const std::vector<BoxInstance>& boxes, const glm::mat4& viewProjection,
        const glm::vec3& camera, const glm::vec3& sky);

private:
    Shader shader_;
    GLuint vertexArray_ = 0;
    GLuint vertices_ = 0;
    GLuint instances_ = 0;
};

}
