#pragma once

#include <glm/glm.hpp>

namespace milara {

class PhysicsWorld;

// Une voiture que Luca peut conduire. Conduite simple et solide : pas de tonneaux.
class Vehicle {
public:
    struct Controls {
        float throttle = 0.0f; // -1 (recule) a 1
        float steer = 0.0f;    // -1 (gauche) a 1 (droite)
        bool handbrake = false;
    };

    void place(int model, const glm::vec3& position, float yaw);
    void update(const PhysicsWorld& world, const Controls& controls, float seconds);

    int model = -1;             // numero du modele d'objet
    glm::vec3 position{0.0f};   // sol sous le centre
    float yaw = 0.0f;           // 0 = vers z positif
    float speed = 0.0f;         // m/s, negatif en marche arriere
    float crash = 0.0f;         // force du dernier choc, remise a zero par le jeu

    glm::vec3 forward() const;
    glm::mat4 transform() const; // pour le dessin : les modeles regardent vers x

private:
    float ground(const PhysicsWorld& world, const glm::vec3& at) const;

    float steer_ = 0.0f;
    float slide_ = 0.0f; // derive laterale, m/s
    float pitch_ = 0.0f;
    float roll_ = 0.0f;
    float fall_ = 0.0f;
};

}
