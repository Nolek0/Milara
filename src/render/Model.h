#pragma once

#include "physics/PhysicsWorld.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace milara {

// Contenu d'un fichier .mdl, fabrique par tools/convert_model.py.
struct ModelData {
    struct Vertex {
        float position[3];
        signed char normal[4];
        float uv[2];
        unsigned char color[4];
    };
    struct Mip {
        int size = 0;
        std::vector<unsigned char> bytes; // BC3
    };

    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    std::vector<Mip> mips;
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};

    bool load(const std::string& path); // faux si le fichier est absent ou abime
};

// Un modele texture sur la carte graphique, dessine une ou plusieurs fois.
class StaticModel {
public:
    bool init(const ModelData& data);
    void shutdown();
    void draw(const std::vector<BoxInstance>& instances, bool withTexture) const;

    glm::vec3 center() const { return center_; }
    float radius() const { return radius_; }
    int triangles() const { return count_ / 3; }

private:
    GLuint vertexArray_ = 0;
    GLuint vertices_ = 0;
    GLuint indices_ = 0;
    GLuint instances_ = 0;
    GLuint texture_ = 0;
    GLsizei count_ = 0;
    glm::vec3 center_{0.0f};
    float radius_ = 0.0f;
};

}
