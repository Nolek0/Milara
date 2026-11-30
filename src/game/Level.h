#pragma once

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace milara {

class PhysicsWorld;

// Un decor lu dans assets/levels.
class Level {
public:
    bool load(const std::string& path, PhysicsWorld& world);
    void resetCrates(PhysicsWorld& world) const;

    glm::vec3 spawn() const { return spawn_; }
    float spawnYaw() const { return spawnYaw_; }
    const std::vector<glm::vec3>& path() const { return path_; } // trajet de mesure
    struct Prop {
        std::string file;
        glm::vec3 position;
        float yaw;
        float range; // distance d'affichage, 0 = sans limite
    };
    const std::vector<Prop>& props() const { return props_; } // modeles a dessiner
    const std::string& ground() const { return ground_; } // carte du sol, vide sinon
    int boxCount() const { return boxCount_; }
    int crateCount() const { return static_cast<int>(crates_.size()); }

private:
    struct Crate {
        glm::vec3 center;
        glm::vec3 halfSize;
        glm::vec3 color;
    };

    std::vector<Crate> crates_;
    std::vector<Prop> props_;
    std::string ground_;
    std::vector<glm::vec3> path_;
    glm::vec3 spawn_{0.0f};
    float spawnYaw_ = 0.0f;
    int boxCount_ = 0;
};

}
