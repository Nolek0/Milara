#pragma once

#include "render/Graphics.h"
#include "render/InstancedMesh.h"
#include "render/Materials.h"
#include "render/Model.h"
#include "render/PostProcess.h"
#include "render/Shader.h"
#include "render/ShadowMap.h"

#include <string>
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
    // Pose un modele de assets/models. Chaque fichier n'est charge qu'une fois.
    bool addModel(const std::string& file, const glm::mat4& transform);
    void draw(const View& view, const std::vector<BoxInstance>& boxes,
        const std::vector<BoxInstance>& characters, const Graphics& graphics,
        int outputWidth, int outputHeight, float scale);

    int visibleBoxes() const { return static_cast<int>(visible_.size()); }
    int visibleTriangles() const { return triangles_; } // modeles seulement
    int renderWidth() const { return post_.renderWidth(); }
    int renderHeight() const { return post_.renderHeight(); }

private:
    struct Placed {
        std::string file;
        StaticModel model;
        std::vector<BoxInstance> all;
        std::vector<BoxInstance> visible;
    };

    void cull(const View& view, const std::vector<BoxInstance>& boxes);

    Shader surface_;
    Shader sky_;
    InstancedMesh cube_;
    InstancedMesh capsule_;
    ShadowMap shadows_;
    Materials materials_;
    std::vector<Placed> models_;
    int triangles_ = 0;
    PostProcess post_;
    std::vector<std::pair<float, const BoxInstance*>> order_;
    std::vector<BoxInstance> visible_;
    GLuint emptyArray_ = 0;
    bool ready_ = false;
    bool shadowsReady_ = false;
};

}
