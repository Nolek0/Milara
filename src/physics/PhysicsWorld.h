#pragma once

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace milara {

struct BoxInstance {
    glm::mat4 transform; // position, rotation et taille
    glm::vec4 color;
};

// Le monde physique. Rien de Jolt ne sort de PhysicsWorld.cpp.
class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    void addStatic(glm::vec3 center, glm::vec3 halfSize, glm::vec4 color);
    bool addBox(glm::vec3 center, glm::vec3 halfSize, glm::vec4 color); // false si le monde est plein
    void removeBoxes();
    void explode(glm::vec3 center, float radius, float speed);

    // Avance du temps ecoule, par pas fixes de 1/60 s. Renvoie le nombre de pas.
    int update(float seconds);

    int boxCount() const;
    int activeCount() const;
    float lastMs() const; // temps de calcul du dernier update
    int threadCount() const;
    void collect(std::vector<BoxInstance>& out) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
