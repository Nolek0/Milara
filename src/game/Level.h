#pragma once

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace milara {

class CityCollisions;
class PhysicsWorld;

// Un decor lu dans assets/levels.
class Level {
public:
    bool load(const std::string& path, PhysicsWorld& world, CityCollisions* collisions = nullptr);
    void resetCrates(PhysicsWorld& world) const;

    glm::vec3 spawn() const { return spawn_; }
    float spawnYaw() const { return spawnYaw_; }
    const std::vector<glm::vec3>& path() const { return path_; } // trajet de mesure
    struct Prop {
        std::string file;
        glm::vec3 position;
        float yaw;
        float range; // distance d'affichage, 0 = sans limite
        std::string ground; // carte du sol, vide sinon
        glm::vec3 low;   // limites du modele, nulles si inconnues
        glm::vec3 high;
    };
    const std::vector<Prop>& props() const { return props_; } // modeles a dessiner
    const std::vector<std::string>& propModels() const { return propModels_; } // objets repetes
    const std::vector<float>& propRanges() const { return propRanges_; }
    const std::vector<std::string>& propNear() const { return propNear_; } // versions de pres, vides si aucune
    const std::string& propFile() const { return propFile_; }
    struct Place { // lieu a montrer sur la carte
        std::string name, title;
        float x = 0.0f, z = 0.0f;
    };
    const std::string& mapFile() const { return mapFile_; }
    const std::vector<Place>& places() const { return places_; }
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
    std::vector<std::string> propModels_;
    std::vector<float> propRanges_;
    std::vector<std::string> propNear_;
    std::string propFile_;
    std::string mapFile_;
    std::vector<Place> places_;
    std::vector<glm::vec3> path_;
    glm::vec3 spawn_{0.0f};
    float spawnYaw_ = 0.0f;
    int boxCount_ = 0;
};

}
