#pragma once

#include "physics/PhysicsWorld.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <istream>
#include <string>
#include <vector>

namespace milara {

// Contenu d'un fichier .mdl, fabrique par tools/convert_model.py.
struct ModelData {
    struct Vertex {
        float position[3];
        signed char normal[4];
        float uv[2];
        unsigned char color[4]; // teinte, puis numero de matiere
    };

    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};

    static bool bounds(const std::string& path, glm::vec3& low, glm::vec3& high); // sans lire le reste
    bool load(const std::string& path); // faux si le fichier est absent ou abime
    bool read(std::istream& stream);    // au milieu d'un fichier plus grand
};

// Carte du sol d'un carre de ville : rues, marquages, herbe et eau.
struct GroundData {
    int size = 0;
    float x = 0.0f; // coin, en metres
    float z = 0.0f;
    float span = 0.0f;
    std::vector<unsigned char> bytes; // rvba

    bool load(const std::string& path);
};

// Un modele sur la carte graphique, dessine une ou plusieurs fois.
class StaticModel {
public:
    void init(const ModelData& data);
    void shutdown();
    void draw(const std::vector<BoxInstance>& instances) const;
    void share(GLuint instances) const; // prend ses places dans un tampon commun
    void drawShared(int first, int count) const;
    float height() const { return center_.y; }

    glm::vec3 center() const { return center_; }
    float radius() const { return radius_; }
    bool loaded() const { return vertexArray_ != 0; }
    int triangles() const { return count_ / 3; }

private:
    GLuint vertexArray_ = 0;
    GLuint vertices_ = 0;
    GLuint indices_ = 0;
    GLuint instances_ = 0;
    GLsizei count_ = 0;
    mutable BoxInstance sent_{glm::mat4(0.0f), glm::vec4(0.0f)}; // derniere place envoyee, si elle etait seule
    glm::vec3 center_{0.0f};
    float radius_ = 0.0f;
};

}
