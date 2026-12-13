#pragma once

#include <functional>

#include "game/Animator.h"
#include "game/CityCollisions.h"
#include "game/CityLife.h"
#include "game/CityMap.h"
#include "game/FollowCamera.h"
#include "game/Gameplay.h"
#include "game/Level.h"
#include "game/Player.h"
#include "game/Story.h"
#include "game/Weather.h"
#include "game/Fleet.h"
#include "physics/PhysicsWorld.h"
#include "render/SceneRenderer.h"

#include <memory>
#include <string>
#include <vector>

namespace milara {

class FrameStats;
class Input;
class Window;

enum class Control {
    Player,    // le joueur dirige Luca
    Camera,    // menu ouvert : seul le stick droit agit
    Automatic, // trajet de mesure, toujours le meme
};

struct HudInfo {
    int targetFps = 30;
    float gpuMs = 0.0f;
    float scale = 1.0f;
};

// Luca dans la rue de test.
class StreetScene {
public:
    // step : appelee entre les etapes du chargement (part faite de 0 a 1, ce qui se charge), pour l'ecran de chargement.
    bool init(const Gameplay& gameplay, const std::function<void(float, const char*)>& step = {});
    void shutdown();
    void restart(); // Luca et les caisses au depart
    void update(const Input& input, float seconds, Control control);
    void setQuality(const Quality& quality, int level);
    void draw(const Window& window, const Graphics& graphics, float scale);
    void drawHud(const Window& window, const FrameStats& stats, const HudInfo& info) const; // objectifs, carte, dialogues
    // Carte plein ecran (bouton -) : le jeu est en pause pendant ce temps.
    void openMap();
    void updateMap(const Input& input, float seconds);
    void drawMap(const Window& window) const;
    void showroom(const std::string& car); // essai : toutes les voitures, ou au volant de l'une
    void startSound() { soundOn_ = audio_.init(); }
    float soundLevel(int frames) { return audio_.test(frames); }
    std::string whereText() const; // place, qualite et nombre de choses dessinees
    Weather& weather() { return weather_; }
    std::string passes() const { return renderer_.passes(); }
    void pilot() { story_.pilot(true); }
    std::string storyWhere() const { return story_.where(); }
    void startStory(const std::string& mission); // "" : partie normale
    void drawOverlay(const Window& window, const FrameStats& stats, const HudInfo& info) const;

private:
    void loadPeople();
    void goTo(const glm::vec3& place, float yaw);
    Story::Now storyNow(const Input& input, float seconds);
    float groundAt(glm::vec3 from) const;
    bool startClimb();              // mur bas, voiture : Luca grimpe dessus ou passe par-dessus
    void climb(float seconds);
    void followPath(float seconds, glm::vec2& stick, bool& sprint);

    Gameplay gameplay_;
    PhysicsWorld world_;
    CityCollisions collisions_; // apres world_ : son fil s'arrete avant
    Level level_;
    Player player_;
    FollowCamera camera_;
    SceneRenderer renderer_;
    std::vector<BoxInstance> boxes_;
    std::vector<BoxInstance> characters_;
    ClipSet clips_;
    CityLife life_;
    Story story_;
    Story::Now now_;
    Story::Wishes wishes_;
    bool storyOn_ = false;
    Fleet fleet_;
    Audio audio_;
    bool soundOn_ = false;
    float lookAway_ = 0.0f;
    std::vector<std::unique_ptr<Person>> people_; // Luca en premier
    std::vector<CharacterInstance*> drawn_;
    Weather weather_;
    CityMap map_;
    struct ThingModel {
        StaticModel solid;
        StaticModel glass;
        bool tried = false;
    };
    std::map<std::string, ThingModel> thingModels_;
    void drawThings();
    void soundscape(float seconds, const View& view);
    float stepWait_ = 0.0f;
    float musicWait_ = 20.0f;
    std::string track_;
    bool sheltered_ = false;
    // Portes des maisons : fondu au noir, on charge la maison seule (ou la ville), puis retour.
    enum class Door { None, Darken, Swap, Lighten };
    Door door_ = Door::None;
    float doorFade_ = 0.0f;      // 0 : image normale, 1 : noir
    std::string doorInside_;     // dedans_<lieu> vise, vide pour la ville
    int doorFrames_ = 0;
    void indoors(); // charge la maison seule, ou la ville en sortant
    bool doorBusy() const { return door_ == Door::Darken || door_ == Door::Swap; }
    float shelterWait_ = 0.0f;
    float shake_ = 0.0f;
    bool voiced_ = false;
    int radio_ = 0;
    bool crouched_ = false;
    struct Climb {
        bool on = false;
        float time = 0.0f;
        float length = 1.0f;
        glm::vec3 from{0.0f};
        glm::vec3 top{0.0f};
        glm::vec3 to{0.0f};
    } climb_;
    int wallTurn_ = 0;
    float climbTest_ = 0.0f; // essai : grimpe sur une voiture garee
    mutable std::vector<std::pair<const CharacterInstance*, bool>> walls_; // personnages caches
    int qualityLevel_ = 0;
    // Combat a mains nues : ZR enchaine trois coups (direct, crochet, serie), Y esquive.
    struct Fight {
        int move = -1;         // coup en cours, -1 si aucun
        int last = -1;         // dernier coup donne, pour enchainer
        float time = 0.0f;     // depuis le debut du coup
        float since = 9.0f;    // depuis la fin du dernier coup
        float queued = 0.0f;   // ZR appuye en avance (memoire courte)
        int hits = 0;          // touches deja comptees dans ce coup
        float dodge = 0.0f;    // esquive en cours
        float lunge = 0.0f;    // petit pas vers l'adversaire
        glm::vec3 dir{0.0f};   // sens de l'esquive ou du pas
    } fight_;
    void updateFight(const Input& input, float seconds, bool control);
    std::string lucaClip_ = "breathing idle";
    float lastSeconds_ = 0.0f;
    std::size_t pathIndex_ = 0;
    float pathTime_ = 0.0f; // depuis le depart du trajet
    float pointTime_ = 0.0f; // sur le point en cours
    float physicsMs_ = 0.0f;
};

}
