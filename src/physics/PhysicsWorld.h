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
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
