#pragma once

#include "render/InstancedMesh.h"
#include "render/Shader.h"

#include <array>
#include <functional>
#include <vector>

namespace milara {

// Ombres du soleil en deux niveaux : net pres de la camera, plus grossier ensuite.
class ShadowMap {
public:
    static constexpr int kCascades = 3;
    static constexpr int kSize = 1024;

    bool init();
    void shutdown();
    void render(const glm::vec3& camera, const glm::vec3& forward, const glm::vec3& sun,
        const std::vector<BoxInstance>& boxes, const std::vector<BoxInstance>& characters,
        InstancedMesh& cube, InstancedMesh& capsule, const std::function<void(const glm::vec3&, float, int)>& drawModels,
        const std::function<void(const glm::mat4&, int)>& drawPeople);
    void bind(const Shader& shader) const; // texture et matrices pour les surfaces

private:
    Shader shader_;
    int turn_ = 0;
    bool drawn_ = false;
    GLuint texture_ = 0;
    GLuint framebuffers_[kCascades] = {};
    std::array<glm::mat4, kCascades> matrices_{};
    std::array<glm::vec3, kCascades> scales_{};
    std::array<glm::vec3, kCascades> offsets_{};
    glm::mat4 turned_{1.0f}; // repere du soleil, le meme pour les trois niveaux
    std::vector<BoxInstance> casters_;
};

}
