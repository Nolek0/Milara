#pragma once

#include "render/InstancedMesh.h"
#include "render/Shader.h"

#include <vector>

namespace milara {

struct View {
    glm::mat4 projection{1.0f};
    glm::mat4 view{1.0f};
    glm::vec3 position{0.0f};
};

// Dessine le ciel, les boites et Luca.
class SceneRenderer {
public:
    bool init(float characterRadius, float characterHeight);
    void shutdown();
    void draw(const View& view, const std::vector<BoxInstance>& boxes,
        const std::vector<BoxInstance>& characters);

private:
    Shader surface_;
    Shader sky_;
    InstancedMesh cube_;
    InstancedMesh capsule_;
    GLuint emptyArray_ = 0;
    bool ready_ = false;
};

}
