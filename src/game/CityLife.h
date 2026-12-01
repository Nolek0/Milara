#pragma once

#include "game/Animator.h"
#include "render/SceneRenderer.h"

#include "milara_ai/ai_world.h"
#include "milara_ai/json.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace milara {

class PhysicsWorld;

// La vie de la ville : passants et voitures menes par l'IA (dossier ai/).
class CityLife : public mai::WorldView {
public:
    struct Luca {
        glm::vec3 position{0.0f};
        glm::vec3 velocity{0.0f};
        float yaw = 0.0f;
        bool crouched = false;
        bool sprinting = false;
        bool driving = false;
    };

    bool init(const ClipSet* clips, PhysicsWorld* world, const std::vector<std::string>& propModels);
    void shutdown();
    bool ready() const { return ready_; }

    void update(const Luca& luca, const View& view, float seconds);
    void fill(const Luca& luca, float seconds); // fait vivre la ville avant l'arrivee de Luca
    void punch();      // Luca frappe devant lui
    bool hitLuca();    // vrai une fois si un PNJ vient de frapper Luca
    void setPeople(float share) { share_ = share; }
    const mai::NavGraph& graph() const { return graph_; }
    std::vector<CharacterModel*> models() const;
    void alert(int level);           // la police cherche Luca
    // Luca prend la voiture de l'IA la plus proche. Renvoie le modele, ou -1.
    int takeCar(const glm::vec3& near, glm::vec3& place, float& yaw);
    void runOver(const glm::vec3& place, float yaw, float speed); // la voiture de Luca touche des passants
    int stars() const { return ready_ ? world_.wanted().level : 0; }
    int pedestrians() const { return shownPeople_; }
    int cars() const { return shownCars_; }
    float milliseconds() const { return milliseconds_; }

    void collect(std::vector<CharacterInstance*>& people) const;
    // Voitures a dessiner : numero du modele d'objet, et place.
    const std::vector<std::pair<int, glm::mat4>>& carPlaces() const { return carPlaces_; }

    // Ce que l'IA demande au jeu.
    mai::RayResult raycast(const mai::Vec3& from, const mai::Vec3& to) const override;
    float groundHeight(float x, float z) const override;
    float lightLevel(const mai::Vec3& p) const override;
    mai::PlayerState player() const override;
    bool visibleToCamera(const mai::Vec3& p, float radius) const override;
    mai::WeatherState weather() const override;
    int drainEvents(mai::GameEvent* out, int maxCount) override;

private:
    static constexpr int kPeople = 36; // passants dessines au plus
    static constexpr int kSolidCars = 10;

    struct Body {
        CharacterInstance instance;
        Animator animator;
        mai::EntityId who = mai::kNoEntity;
        int model = 0;
        float waited = 0.0f;
        mai::PedAnim shown = mai::PedAnim::Count;
        bool used = false;
    };

    void dress(Body& body, const mai::PedAgent& ped, int model);
    void show(Body& body, const mai::PedAgent& ped, float seconds, float away, int frame);
    void placeCars(float seconds);

    const ClipSet* clips_ = nullptr;
    PhysicsWorld* physics_ = nullptr;
    mai::NavGraph graph_;
    mai::ObstacleMap obstacles_;
    mai::AiWorld world_;
    mutable mai::EventQueue<64> events_;
    std::vector<std::unique_ptr<CharacterModel>> models_;
    std::vector<std::unique_ptr<Body>> bodies_;
    std::vector<int> carModels_;
    std::vector<std::pair<int, glm::mat4>> carPlaces_;
    mutable std::unordered_map<long long, float> ground_;
    Luca luca_;
    View view_;
    glm::vec4 planes_[6];
    float milliseconds_ = 0.0f;
    float bumpWait_ = 0.0f;
    float share_ = 1.0f;  // part des passants a dessiner
    float owed_ = 0.0f;   // temps que l'IA doit encore vivre
    int shownPeople_ = 0;
    int shownCars_ = 0;
    int frame_ = 0;
    bool hit_ = false;
    bool ready_ = false;
    bool filling_ = false;
};

}
