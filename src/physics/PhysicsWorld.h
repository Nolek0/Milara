#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace milara {

// Aspect d'une boite, choisi dans le shader.
// Textured : modele ; Hidden : collision sans dessin.
enum class Material { Plain, Road, Windows, Paving, Light, Textured, Hidden };

enum class Solidity {
    None,  // decor sans collision
    Thin,  // bloque Luca mais pas la camera (poteaux)
    Solid, // bloque tout
};

struct BoxInstance {
    glm::mat4 transform; // position, rotation et taille
    glm::vec4 color; // a = Material
};

// Voiture conduite par Luca, simulee par Jolt (roues, ressorts, moteur, boite).
// Repere du modele : x vers l'avant, y vers le haut, z vers la droite ; origine au sol.
struct CarSpec {
    struct Wheel {
        glm::vec3 at{0.0f}; // centre de la roue
        bool front = false;
    };
    glm::vec3 low{0.0f}, high{0.0f}; // boite de la caisse
    std::vector<Wheel> wheels;
    float wheelRadius = 0.32f;
    float wheelWidth = 0.22f;
    float mass = 1300.0f;
    float power = 80.0f; // kW
    float top = 45.0f;   // m/s
    float grip = 9.2f;
    int drive = 0;       // 0 avant, 1 arriere, 2 quatre roues
    float idle = 850.0f;
    float redline = 6500.0f;
    bool truck = false;
    bool race = false;
};

struct CarState {
    glm::vec3 position{0.0f}; // origine du modele
    glm::vec4 turn{0, 0, 0, 1}; // quaternion x y z w
    glm::vec3 velocity{0.0f};
    float speed = 0.0f; // le long de l'avant, m/s
    float rpm = 0.0f;
    int gear = 1;       // negatif en marche arriere
    float spin = 0.0f;  // angle d'une roue libre
    float driveSpin = 0.0f; // angle d'une roue motrice
    float skid = 0.0f;  // 0 adhere, 1 glisse
    int touching = 0;   // roues au sol
};

// Un choc de la voiture de Luca, vu par Jolt.
struct CarHit {
    glm::vec3 point{0.0f};  // dans le monde
    glm::vec3 normal{0.0f}; // de la voiture vers ce qu'elle touche
    float speed = 0.0f;     // vitesse de rapprochement, m/s
    int loose = -1;         // le corps libre touche, -1 sinon
};

// Un corps libre (epave) qui percute un obstacle mobile (voiture du trafic, par exemple).
struct LooseHit {
    int loose = -1;
    int mover = -1;          // numero donne a moveMover
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f};  // de l'epave vers l'obstacle
    float speed = 0.0f;      // vitesse de rapprochement, m/s
};

// Le monde physique. Rien de Jolt ne sort de PhysicsWorld.cpp.
struct PreparedMesh; // triangles de collision prets a poser

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    void addStatic(glm::vec3 center, glm::vec3 halfSize, glm::vec3 color,
        Material material = Material::Plain, Solidity solidity = Solidity::Solid);
    // Decor fixe en triangles, sans dessin.
    // La preparation est lourde et peut se faire dans un autre fil.
    static std::shared_ptr<PreparedMesh> prepareMesh(
        const std::vector<glm::vec3>& points, const std::vector<std::uint32_t>& indices); // vide si rien
    bool addPrepared(const PreparedMesh& mesh, Solidity solidity, std::uint32_t& body);
    void removePrepared(std::uint32_t body);
    bool addBox(glm::vec3 center, glm::vec3 halfSize, glm::vec3 color); // false si le monde est plein
    void removeBoxes();
    // Obstacle mobile mene par le jeu (voitures de l'IA), cree au premier appel.
    void moveMover(int index, glm::vec3 center, float yaw, glm::vec3 half, float seconds);
    void explode(glm::vec3 center, float radius, float speed);
    // Corps libres : voitures percutees, motos, poubelles. Renvoie un numero, -1 si c'est plein.
    int addLoose(glm::vec3 center, glm::vec3 half, const glm::mat4& turn, float mass, glm::vec3 speed, glm::vec3 spin);
    void removeLoose(int id);
    bool loosePose(int id, glm::mat4& pose, glm::vec3& speed) const;
    void shoveLoose(int id, glm::vec3 speed, glm::vec3 spin); // vitesse ajoutee
    // La voiture que Luca conduit pousse les corps libres. half nul : rien.
    void movePusher(glm::vec3 center, float yaw, glm::vec3 half, float seconds);

    // Une seule voiture Jolt a la fois. serial : qui la possede.
    bool createCar(unsigned serial, const CarSpec& spec, glm::vec3 position, float yaw, glm::vec3 velocity);
    void removeCar();
    unsigned carSerial() const; // 0 : pas de voiture
    // forward -1..1, right -1..1 (braquage voulu), brake et handbrake 0..1, road : adherence 0..1
    void driveCar(float forward, float right, float brake, float handbrake, float road);
    bool carState(CarState& out) const;
    void setCarVelocity(glm::vec3 velocity); // apres un choc compte par le jeu
    bool takeCarHit(CarHit& out); // le choc le plus fort depuis le dernier appel
    bool takeLooseHit(LooseHit& out); // un choc d'epave contre un obstacle mobile, depuis le dernier appel

    // Une epave qui reste une vraie voiture : roues, suspension, pneus et freins (sans moteur).
    // origin : place du modele (x avant, y haut), comme pour createCar. Meme numero que addLoose.
    int addLooseCar(const CarSpec& spec, const glm::mat4& origin, glm::vec3 middle, glm::vec3 speed, glm::vec3 spin);
    void brakeLooseCar(int id, float brake, float handbrake); // le conducteur (ou le frein a main)
    void settleLooseCar(int id);   // plus de roues : un simple corps (moins de calcul)
    bool looseCarWheels(int id, float& spin, float& skid) const; // pour l'image et le son

    // Luca. La position est celle des pieds.
    void createCharacter(glm::vec3 feet, float radius, float height);
    void placeCharacter(glm::vec3 feet);
    void setCharacterVelocity(glm::vec3 horizontal);
    bool jumpCharacter(float speed); // faux si Luca est deja en l'air
    glm::vec3 characterPosition() const; // lissee entre deux pas de physique
    glm::vec3 characterVelocity() const;
    bool characterOnGround() const;

    // Part du trajet libre, de 0 (bloque tout de suite) a 1 (rien devant).
    float castSphere(glm::vec3 from, glm::vec3 to, float radius) const;

    // Pareil, contre tout : poteaux, voitures garees, obstacles mobiles.
    float castAll(glm::vec3 from, glm::vec3 to, float radius) const;

    // Avance du temps ecoule, par pas fixes de 1/60 s. Renvoie le nombre de pas.
    int update(float seconds);

    int boxCount() const;
    int activeCount() const;
    float lastMs() const; // temps de calcul du dernier update
    int threadCount() const;
    void collect(std::vector<BoxInstance>& out) const;

private:
    int keepLoose(std::uint32_t body, glm::vec3 offset);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
