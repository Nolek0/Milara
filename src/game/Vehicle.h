#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

namespace milara {

class PhysicsWorld;
struct CarSpec;
struct VehicleType;

// Une bosse dans la tole, dans le repere du modele (x avant, y haut, z droite).
struct Dent {
    glm::vec3 at{0.0f};   // centre
    glm::vec3 push{0.0f}; // enfoncement (direction et profondeur, metres)
    float radius = 0.5f;
};

// Ce que Jolt doit savoir d'un type de vehicule (roues, masse, moteur).
CarSpec vehicleSpec(const VehicleType& type);

// Ajoute (ou creuse) une bosse. toModel : du monde au repere du modele ; inward : vers l'interieur ; force : m/s.
void addDent(std::vector<Dent>& dents, const glm::mat4& toModel, const glm::vec3& point, const glm::vec3& inward, float force);

// Une voiture que Luca peut conduire. Conduite simple et solide : pas de tonneaux.
class Vehicle {
public:
    struct Controls {
        float throttle = 0.0f; // -1 (freine, recule) a 1
        float steer = 0.0f;    // -1 (gauche) a 1 (droite)
        bool handbrake = false;
    };

    void place(const VehicleType* type, int index, const glm::vec3& position, float yaw, const glm::vec3& color);
    void update(PhysicsWorld& world, const Controls& controls, float seconds);
    void rest(const PhysicsWorld& world, float seconds); // sans conducteur : ralentit, portes, roues

    static bool jolt; // conduite par le moteur physique Jolt (gameplay.json)

    const VehicleType* type = nullptr;
    unsigned serial = 0;        // propre a chaque voiture placee
    int index = -1;             // numero dans VehicleSet
    glm::vec3 position{0.0f};   // sol sous le centre
    float yaw = 0.0f;           // 0 = vers z positif
    float speed = 0.0f;         // m/s, negatif en marche arriere
    float health = 100.0f;
    float road = 1.0f;          // adherence : pluie, neige
    float burning = -1.0f;      // temps avant l'explosion, -1 sinon
    float crash = 0.0f;         // force du dernier choc, remise a zero par le jeu
    glm::vec3 color{1.0f};
    std::vector<float> doors;   // ouverture de chaque morceau, de 0 a 1
    std::vector<float> wanted;  // ouverture voulue
    std::vector<Dent> dents;    // tole enfoncee par les chocs

    // Un choc au point donne (monde) : bosse, et les portieres ou le capot tout pres se faussent.
    void hit(const glm::vec3& point, const glm::vec3& inward, float force);

    // Pour l'image et le son.
    float spin = 0.0f;          // angle des roues
    float driveSpin = 0.0f;     // angle des roues motrices (elles peuvent patiner)
    float steer = 0.0f;         // braquage des roues avant, en radians
    float rpm = 0.0f;
    float load = 0.0f;          // appui sur l'accelerateur, 0 a 1
    float skid = 0.0f;          // 0 : adhere, 1 : glisse ou patine fort
    int gear = 1;
    bool running = false;       // moteur allume
    bool braking = false;

    glm::vec3 forward() const;
    glm::mat4 transform() const; // pour le dessin : les modeles regardent vers x
    glm::mat4 ground() const;    // sans le roulis de la caisse, pour les roues
    glm::vec3 world(const glm::vec3& local) const; // point du vehicule dans le monde

private:
    float floorAt(const PhysicsWorld& world, const glm::vec3& at) const;
    void settle(const PhysicsWorld& world, float rate, float push, float seconds);
    void moveDoors(float seconds);
    void updateOld(const PhysicsWorld& world, const Controls& controls, float seconds);
    void updateJolt(PhysicsWorld& world, const Controls& controls, float seconds);

    bool physical_ = false;   // menee par Jolt : pose_ donne la caisse
    glm::quat pose_{1, 0, 0, 0};
    glm::vec3 lastPlace_{0.0f};
    glm::vec3 lastVelocity_{0.0f};
    float lastSpeed_ = 0.0f;

    float slide_ = 0.0f; // derive laterale, m/s
    float pitch_ = 0.0f;
    float roll_ = 0.0f;
    float leanPitch_ = 0.0f; // mouvements de caisse sur les ressorts
    float leanRoll_ = 0.0f;
    float leanPitchSpeed_ = 0.0f;
    float leanRollSpeed_ = 0.0f;
    float fall_ = 0.0f;
    float shift_ = 0.0f;     // temps du changement de vitesse
    bool still_ = false;
};

}
