#pragma once

#include "render/Shader.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <vector>

namespace milara {

// Fumee et poussiere : des disques doux tournes vers la camera. Et les traces de pneus au sol.
class Particles {
public:
    struct Puff {
        glm::vec3 place{0.0f};
        glm::vec3 speed{0.0f};
        glm::vec3 color{0.8f};
        float size = 0.2f;
        float grow = 0.8f;   // m/s
        float alpha = 0.4f;
        float life = 1.0f;   // secondes
        float age = 0.0f;
        float turn = 0.0f;
    };

    bool init();
    void shutdown();
    void clear();
    void add(const Puff& puff);
    // Trace de pneu : un bout de bande entre deux points.
    void mark(const glm::vec3& from, const glm::vec3& to, float width, float strength);
    void update(float seconds);
    void draw(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& camera);
    int count() const { return static_cast<int>(puffs_.size()); }

private:
    static constexpr std::size_t kMost = 320;
    static constexpr std::size_t kMarks = 900; // bouts de traces

    struct Vertex { // une instance de fumee, ou un coin de trace
        glm::vec4 place; // w : taille
        glm::vec4 color; // a : opacite
        glm::vec4 extra; // x : angle, y : genre (0 fumee, 1 trace)
    };
    struct Mark {
        glm::vec3 corner[4];
        float strength = 0.0f;
        float age = 0.0f;
    };

    Shader shader_;
    Shader marks_;
    GLuint array_ = 0;
    GLuint buffer_ = 0;
    GLuint markArray_ = 0;
    GLuint markBuffer_ = 0;
    std::vector<Puff> puffs_;
    std::vector<Mark> strips_;
    std::size_t nextMark_ = 0;
    std::vector<Vertex> sent_;
    std::vector<glm::vec4> corners_;
    bool ready_ = false;
};

}
