#pragma once

#include <array>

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
class VehicleSet;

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

    bool init(const ClipSet* clips, PhysicsWorld* world);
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
    // Les voitures de l'IA a dessiner cette image.
    struct Traffic {
        unsigned id = 0;
        glm::vec3 place{0.0f};
        float yaw = 0.0f;
        float speed = 0.0f;
        float steer = 0.0f;
        float seconds = 0.0f;
        bool police = false;
    };
    const std::vector<Traffic>& traffic() const { return traffic_; }
    void setVehicles(const VehicleSet* set) { vehicles_ = set; }
    // Luca prend la voiture de l'IA la plus proche, si elle est presque arretee.
    bool takeCar(const glm::vec3& near, glm::vec3& place, float& yaw, unsigned& id, bool& police);
    void runOver(const glm::vec3& place, float yaw, float speed); // la voiture de Luca touche des passants
    bool wreckCar(unsigned id); // une voiture du trafic est percutee : elle quitte l'IA
    void blast(const glm::vec3& place, float power); // explosion : les passants fuient ou tombent
    void setHour(float hour) { hour_ = hour; }
    void setWeather(int kind, float strength) { weather_.kind = static_cast<mai::Weather>(kind); weather_.intensity = strength; }
    int stars() const { return ready_ ? world_.wanted().level : 0; }
    int pedestrians() const { return shownPeople_; }
    int cars() const { return shownCars_; }
    float milliseconds() const { return milliseconds_; }

    void block(const glm::vec3& place, float yaw, float length, float width, float speed); // voiture de Luca : le trafic s'arrete
    void phones(std::vector<BoxInstance>& out) const;
    void collect(std::vector<CharacterInstance*>& people) const;

    // Ce que l'IA demande au jeu.
    mai::RayResult raycast(const mai::Vec3& from, const mai::Vec3& to) const override;
    float groundHeight(float x, float z) const override;
    float lightLevel(const mai::Vec3& p) const override;
    mai::PlayerState player() const override;
    bool visibleToCamera(const mai::Vec3& p, float radius) const override;
    mai::WeatherState weather() const override;
    int drainEvents(mai::GameEvent* out, int maxCount) override;

private:
    static constexpr int kPeople = 44; // passants dessines au plus
    static constexpr int kSolidCars = 10;
public:
    // La voiture du trafic portee par l'obstacle mobile i : son numero + 1 (0 : aucune).
    unsigned solidCar(int i) const { return i >= 0 && i < kSolidCars ? solidIds_[static_cast<std::size_t>(i)] : 0u; }
    static constexpr int solidCars() { return kSolidCars; }
private:
    std::array<unsigned, kSolidCars> solidIds_{};

    struct Body {
        CharacterInstance instance;
        Animator animator;
        mai::EntityId who = mai::kNoEntity;
        int model = 0;
        float waited = 0.0f;
        mai::PedAnim shown = mai::PedAnim::Count;
        bool used = false;
        bool hidden = false; // derriere un mur
    };

    bool behindWall(const glm::vec3& feet, float away) const;
    void dress(Body& body, const mai::PedAgent& ped, int model);
    void show(Body& body, const mai::PedAgent& ped, float seconds, float away, int frame);
    void placeCars(float seconds);

    mai::WeatherState weather_;
    std::vector<mai::CarBlock> blocks_; // voitures de Luca
    const ClipSet* clips_ = nullptr;
    PhysicsWorld* physics_ = nullptr;
    mai::NavGraph graph_;
    mai::ObstacleMap obstacles_;
    mai::AiWorld world_;
    mutable mai::EventQueue<64> events_;
    std::vector<std::unique_ptr<CharacterModel>> models_;
    std::vector<std::unique_ptr<Body>> bodies_;
    const VehicleSet* vehicles_ = nullptr;
    std::vector<Traffic> traffic_;
    std::unordered_map<unsigned, float> headings_; // pour le braquage des roues
    mutable std::unordered_map<long long, float> ground_;
    Luca luca_;
    View view_;
    glm::vec4 planes_[6];
    float milliseconds_ = 0.0f;
    float bumpWait_ = 0.0f;
    float share_ = 1.0f;  // part des passants a dessiner
    float hour_ = 18.0f;
    float owed_ = 0.0f;   // temps que l'IA doit encore vivre
    int shownPeople_ = 0;
    int shownCars_ = 0;
    int frame_ = 0;
    bool hit_ = false;
    bool ready_ = false;
    bool filling_ = false;
};

}
