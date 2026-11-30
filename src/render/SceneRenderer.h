#pragma once

#include "render/Graphics.h"
#include "render/InstancedMesh.h"
#include "render/PostProcess.h"
#include "render/Shader.h"
#include "render/ShadowMap.h"

#include <utility>
#include <vector>

namespace milara {

struct View {
    glm::mat4 projection{1.0f};
    glm::mat4 view{1.0f};
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, 1.0f};
};

// Dessine une image complete : ombres, boites, Luca, ciel, effets.
class SceneRenderer {
public:
    bool init(float characterRadius, float characterHeight);
    void shutdown();
    void draw(const View& view, const std::vector<BoxInstance>& boxes,
        const std::vector<BoxInstance>& characters, const Graphics& graphics,
        int outputWidth, int outputHeight, float scale);

    int visibleBoxes() const { return static_cast<int>(visible_.size()); }
    int renderWidth() const { return post_.renderWidth(); }
    int renderHeight() const { return post_.renderHeight(); }

private:
    void cull(const View& view, const std::vector<BoxInstance>& boxes);

    Shader surface_;
    Shader sky_;
    InstancedMesh cube_;
    InstancedMesh capsule_;
    ShadowMap shadows_;
    PostProcess post_;
    std::vector<std::pair<float, const BoxInstance*>> order_;
    std::vector<BoxInstance> visible_;
    GLuint emptyArray_ = 0;
    bool ready_ = false;
    bool shadowsReady_ = false;
};

}
