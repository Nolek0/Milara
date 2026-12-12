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
    static std::vector<std::string> looseNames(); // objets que les voitures renversent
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
    struct Blast { // une explosion vient d'avoir lieu
        glm::vec3 place{0.0f};
        float power = 1.0f;
    };
    bool takeBlast(Blast& blast);
    void setGrip(float grip) { grip_ = grip; }
    bool lucaBurns(); // vrai une fois : la voiture de Luca a explose avec lui
    glm::vec3 crashTest(const glm::vec3& place, float yaw, bool bike, float speed); // essai : fonce dans une moto ou une voiture garee

private:
    struct Parked { // voiture garee de la ville
        std::size_t ref = 0; // place dans le rendu
        int type = -1;
        glm::vec3 place{0.0f};
        float yaw = 0.0f;
        glm::vec3 color{1.0f};
        bool gone = false;
    };
    struct Wreck { // corps libre : voiture percutee, moto couchee, poubelle
        int body = -1;
        int type = -1;  // numero dans VehicleSet, -1 : objet de la rue
        int model = -1; // objet de la rue
        int kind = 0;
        float scale = 1.0f;
        float mass = 100.0f;
        float health = 100.0f;
        float burning = -1.0f;
        bool burnt = false;
        glm::vec3 color{1.0f};
        glm::vec3 middle{0.0f}; // centre de la boite, dans le repere du modele
        glm::vec3 half{1.0f};
        glm::mat4 pose{1.0f};
        glm::vec3 speed{0.0f};
        float age = 0.0f;
        float lastHit = -1.0f;
        float still = 0.0f;
        std::vector<Dent> dents; // bosses, dans le repere du modele
        bool wheels = false;     // garde ses roues (vraie voiture Jolt, sans moteur)
        int driver = 0;          // 0 : personne (frein a main), 1 : un conducteur qui pile
        float spin = 0.0f;       // roues, pour l'image
        float skid = 0.0f;       // pneus qui glissent, pour le son
    };
    enum Driver { kParked = 0, kDriven = 1, kBox = 2 }; // kBox : une simple boite (explosion)
    struct Contact { // rectangle au sol
        glm::vec2 at{0.0f};
        glm::vec2 ahead{1.0f, 0.0f};
        float length = 0.0f, width = 0.0f; // demi
    };
    static bool touch(const Contact& a, const Contact& b);
    void strike(Vehicle& car, float seconds);
    void stepWrecks(const glm::vec3& luca, float seconds);
    Wreck* wreckVehicle(const VehicleType& type, int index, const glm::mat4& base, const glm::vec3& color, float health, const glm::vec3& speed, const glm::vec3& spin, int driver = kBox);
    // Une voiture du trafic sort de l'IA et devient une epave sur ses roues. Rend nullptr si deja fait.
    Wreck* wreckTraffic(unsigned id, glm::vec3 place, float yaw, float speed, bool police, const glm::vec3& extra, float spin);
    void chainCrashes(); // epaves contre trafic : carambolages
    Wreck* addWreck(const Wreck& wreck, const glm::mat4& turn, const glm::vec3& center, const glm::vec3& speed, const glm::vec3& spin);
    float bounce(Vehicle& car, const glm::vec2& normal, float mass, const glm::vec3& theirs, glm::vec3& shove);
    void hurt(Wreck& wreck, float force);
    void explode(const glm::vec3& place, float power);
    Contact rectangle(const Wreck& wreck) const;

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
        const std::vector<Dent>* dents = nullptr;
        bool lights = false;  // roule : phares allumes la nuit, de pres comme de loin
        float appear = 1.0f;  // vient d'apparaitre : se fond dans l'image
    };

    // level 0 : complete, 1 : allegee, 2 : celle de loin (le meme objet que le decor). fade : voir SceneRenderer::hero.
    void drawShape(const Shape& shape, int level, float fade);
    int nearest(const glm::vec3& luca, float& away) const; // voiture de Luca la plus proche
    int takeParked(const glm::vec3& luca, float within);   // la sort du decor, renvoie son numero dans cars_
    int takeTraffic(const glm::vec3& luca);
    void clearParked(const glm::vec3& place, float yaw, const VehicleType& type); // retire les garees qui genent
    int store(const Vehicle& car, const glm::vec3& luca);
    glm::vec3 doorPlace(const Vehicle& car, const std::string& door) const;
    void nearParked(const glm::vec3& place);

    SceneRenderer* renderer_ = nullptr;
    PhysicsWorld* world_ = nullptr;
    bool physical_ = false;     // la voiture de Luca est menee par Jolt : Jolt fait les rebonds
    void dentWreck(Wreck& w, const glm::vec3& point, const glm::vec3& inward, float force);
    int lastGear_ = 1;          // pour le bruit du levier
    float lastThrottle_ = 0.0f; // pour les petarades au lever de pied
    CityLife* life_ = nullptr;
    VehicleSet set_;
    std::vector<Vehicle> cars_;
    std::vector<Parked> parked_;
    std::map<std::pair<int, int>, std::vector<std::size_t>> cells_; // garees, par carre de 64 m
    std::vector<std::size_t> close_; // garees a moins de 60 m
    std::vector<int> solid_;         // voiture garee de chaque obstacle, -1 si libre
    std::vector<std::size_t> hidden_; // numeros dans parked_
    std::vector<Wreck> wrecks_;
    std::vector<SceneRenderer::Loose> around_;
    std::vector<Blast> blasts_;
    std::vector<glm::vec3> sparks_;
    float grip_ = 1.0f;
    bool lucaBurnt_ = false;
    bool ram_ = false; // essai de choc
    float flames_ = 0.0f;
    glm::vec3 flamesAt_{0.0f};
    std::vector<Shape> shapes_;
    struct Roll {
        float spin = 0.0f;
        int seen = 0;
        float age = 0.0f; // secondes depuis son apparition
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
