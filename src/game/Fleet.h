#pragma once

#include "audio/Audio.h"
#include "game/Vehicle.h"
#include "game/VehicleSet.h"
#include "render/SceneRenderer.h"

#include <glm/glm.hpp>

#include <map>
#include <string>
#include <vector>

namespace milara {

class CityLife;
class FollowCamera;
class Input;
class PhysicsWorld;

// Toutes les voitures : celles de Luca, celles garees, celles du trafic.
class Fleet {
public:
    // Ce que fait Luca : a pied, en train de monter, au volant, en train de descendre.
    enum class State { Foot, Enter, Drive, Leave };

    bool init(SceneRenderer& renderer, PhysicsWorld& world, CityLife* life, const std::vector<std::string>& objects);
    void shutdown();
    bool ready() const { return ready_; }
    const VehicleSet& set() const { return set_; }

    // A pied : X pres d'une voiture. Renvoie vrai si Luca est occupe avec une voiture.
    void update(const Input& input, const glm::vec3& luca, float lucaYaw, bool locked, bool pilot, float seconds);
    void add(const std::string& name, const glm::vec3& place, float yaw); // voiture de mission
    void leaveNow(); // l'histoire deplace Luca
    void showroom(const glm::vec3& place, float yaw); // essai : toutes les voitures alignees
    bool besideParked(const glm::vec3& luca, glm::vec3& place); // pres d'une voiture garee (essai)
    float towardParked(const glm::vec3& from, float& away) const; // cap vers la garee la plus proche (essai)
    bool parkedBack() const; // une voiture prise est revenue dans le decor (essai)
    void tour() { tour_ = 0.001f; } // essai : monte, roule, descend tout seul
    void sit(const std::string& name); // essai : au volant tout de suite

    State state() const { return state_; }
    bool busy() const { return state_ != State::Foot; }
    bool driving() const { return state_ == State::Drive; }
    const Vehicle* car() const { return mine_ < 0 ? nullptr : &cars_[static_cast<std::size_t>(mine_)]; }
    Vehicle* car() { return mine_ < 0 ? nullptr : &cars_[static_cast<std::size_t>(mine_)]; }
    glm::vec3 lucaPlace() const { return lucaPlace_; } // quand busy()
    float lucaYaw() const { return lucaYaw_; }
    const std::string& lucaClip() const { return clip_; }  // attente a jouer
    std::string takeOnce() { std::string out; out.swap(once_); return out; } // animation a lancer une fois
    bool left(glm::vec3& place, float& yaw);               // vrai l'image ou Luca vient de descendre
    bool cockpit() const { return cockpit_ && driving(); }
    glm::vec3 eye() const;      // camera dans l'habitacle
    const std::string& hint() const { return hint_; }

    void place(const View& view);                     // dessins et obstacles de l'image
    void sounds(Audio& audio, const View& view);      // moteurs a entendre
    void smoke(Particles& particles, float seconds);  // fumee, poussiere, traces
    float takeCrash();

private:
    struct Parked { // voiture garee de la ville
        std::size_t ref = 0; // place dans le rendu
        int type = -1;
        glm::vec3 place{0.0f};
        float yaw = 0.0f;
        glm::vec3 color{1.0f};
        bool gone = false;
    };
    struct Shape { // une voiture a dessiner
        const VehicleType* type = nullptr;
        glm::mat4 body{1.0f};
        glm::mat4 base{1.0f};
        glm::vec3 color{1.0f};
        float spin = 0.0f;
        float driveSpin = 0.0f;
        float steer = 0.0f;
        const Vehicle* own = nullptr;
        std::size_t who = 0; // numero dans parked_
        bool parked = false;
        float away = 0.0f;
    };

    void drawShape(const Shape& shape, int level);
    int nearest(const glm::vec3& luca, float& away) const; // voiture de Luca la plus proche
    int takeParked(const glm::vec3& luca, float within);   // la sort du decor, renvoie son numero dans cars_
    int takeTraffic(const glm::vec3& luca);
    void clearParked(const glm::vec3& place, float yaw, const VehicleType& type); // retire les garees qui genent
    int store(const Vehicle& car, const glm::vec3& luca);
    glm::vec3 doorPlace(const Vehicle& car, const std::string& door) const;
    void nearParked(const glm::vec3& place);

    SceneRenderer* renderer_ = nullptr;
    PhysicsWorld* world_ = nullptr;
    CityLife* life_ = nullptr;
    VehicleSet set_;
    std::vector<Vehicle> cars_;
    std::vector<Parked> parked_;
    std::map<std::pair<int, int>, std::vector<std::size_t>> cells_; // garees, par carre de 64 m
    std::vector<std::size_t> close_; // garees a moins de 60 m
    std::vector<int> solid_;         // voiture garee de chaque obstacle, -1 si libre
    std::vector<std::size_t> hidden_; // numeros dans parked_
    std::vector<Shape> shapes_;
    struct Roll {
        float spin = 0.0f;
        int seen = 0;
    };
    std::map<unsigned, Roll> rolls_; // roues du trafic
    std::vector<Audio::Engine> heard_;
    std::vector<std::pair<Audio::Sound, glm::vec3>> sounds_;
    std::map<int, glm::vec3> trails_; // dernier point de trace de chaque roue
    State state_ = State::Foot;
    int mine_ = -1;
    float time_ = 0.0f;
    glm::vec3 lucaPlace_{0.0f};
    glm::vec3 from_{0.0f};
    float lucaYaw_ = 0.0f;
    float fromYaw_ = 0.0f;
    std::string door_ = "porte_ag";
    std::string clip_;
    std::string once_;
    std::string hint_;
    bool out_ = false;
    bool cockpit_ = false;
    bool horn_ = false;
    bool burn_ = false;
    float tour_ = 0.0f;
    State told_ = State::Drive;
    bool ready_ = false;
    float crash_ = 0.0f;
    float puff_ = 0.0f;
    float lookWait_ = 0.0f;
    int frame_ = 0;
    unsigned seed_ = 99;
};

}
