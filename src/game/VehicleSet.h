#pragma once

#include "render/Model.h"

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <vector>

namespace milara {

// Un modele de vehicule : sa fiche et ses morceaux (tools/vehicules.py).
struct VehicleType {
    struct Part {
        std::string name;
        StaticModel solid;
        StaticModel glass;
        bool hinged = false;
        glm::vec3 at{0.0f};
        int axis = 1;       // 0 : coulisse, 1 : autour de la verticale, 2 : autour du travers
        float angle = 0.0f; // ouverte en grand
        glm::vec2 slide{0.0f};
    };
    struct Wheel {
        glm::vec3 at{0.0f};
        bool front = false;
        bool dual = false;
    };

    std::string id;
    std::string title;
    std::vector<Part> parts;
    std::vector<Wheel> wheels;
    std::vector<glm::vec3> exhausts;
    glm::vec3 seat{0.0f};
    glm::vec3 steering{0.0f};
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
    float wheelRadius = 0.32f;
    float wheelWidth = 0.22f;
    float mass = 1300.0f;
    float power = 80.0f; // kW
    float top = 45.0f;   // m/s
    float grip = 9.2f;
    int drive = 0;       // 0 avant, 1 arriere, 2 quatre roues
    int cylinders = 4;
    float idle = 850.0f;
    float redline = 6500.0f;
    float rare = 1.0f;   // part dans le trafic
    bool race = false;
    bool truck = false;
    bool open = false;   // sans toit
    bool ownColor = false;
    glm::vec3 color{1.0f};
    int far = -1;        // modele d'objet de loin

    int part(const std::string& name) const; // -1 si absent
    glm::vec3 half() const { return (high - low) * 0.5f; }
    glm::vec3 middle() const { return (high + low) * 0.5f; }
    glm::mat4 partPlace(const Part& part, float open) const; // dans le repere du vehicule
};

class VehicleSet {
public:
    // objects : les modeles d'objets de la ville ; instances : le tampon commun des places.
    bool load(const std::vector<std::string>& objects, unsigned instances);
    void shutdown();

    int count() const { return static_cast<int>(types_.size()); }
    const VehicleType& type(int index) const { return *types_[static_cast<std::size_t>(index)]; }
    int find(const std::string& id) const;   // avec ou sans le "v_" des objets
    int fromObject(int object) const;        // -1 si l'objet n'est pas un vehicule
    int pick(unsigned seed, bool police) const; // au hasard, selon la rarete
    static unsigned mix(unsigned x); // numero bien melange, pour choisir au hasard
    static glm::vec3 paint(unsigned seed, const VehicleType& type);

private:
    std::vector<std::unique_ptr<VehicleType>> types_;
    std::vector<int> objects_;
};

}
