#pragma once

#include "game/Animator.h"
#include "physics/PhysicsWorld.h"

#include "milara_ai/nav_graph.h"

#include <nlohmann/json.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace milara {

class Input;
class Window;
class CityLife;

// Un personnage place dans le jeu : modele, animation et place.
struct Person {
    std::string name;
    std::unique_ptr<CharacterModel> own; // vide si le modele est partage
    CharacterModel* model = nullptr;
    CharacterInstance body;
    Animator animator;
    glm::vec3 place{0.0f};
    float yaw = 0.0f;
    bool shown = true;
    // Adversaires.
    float health = 100.0f;
    float wait = 0.0f;   // avant le prochain coup
    float strike = 0.0f; // avant que le coup parti touche
    float gone = 0.0f;   // temps depuis qu'il est a terre
    float speed = 0.0f;
    bool down = false;
    float dodge = 0.0f;   // esquive en cours
    float stagger = 0.0f; // sonne par un coup : ni bouger ni frapper
    glm::vec3 slide{0.0f}; // glissade (esquive, recul)
    float pull = 0.0f;    // temps passe a tirer Luca hors de la voiture
    glm::vec3 goal{0.0f}; // cinematique : ou il marche
    bool going = false;
    float pace = 1.4f;    // m/s
    bool calm = false;    // adversaire qui joue une cinematique, ne se bat pas encore
    float delay = 0.0f;   // avant d'entrer en scene
};

// L'histoire : missions en JSON (assets/story), objectifs, dialogues, carte et sauvegarde.
class Story {
public:
    // Ce que le jeu dit a l'histoire a chaque image.
    struct Now {
        const Input* input = nullptr;
        const PhysicsWorld* world = nullptr;
        CityLife* life = nullptr;
        glm::vec3 luca{0.0f};
        float lucaYaw = 0.0f;
        float cameraYaw = 0.0f;
        float speed = 0.0f;   // m/s, a pied ou en voiture
        bool driving = false;
        bool busy = false;    // dans une voiture, ou en train de monter
        float seconds = 0.0f;
        bool speaking = false;    // une voix parle encore
        bool voiced = false;      // la phrase en cours a une voix
        float mouth = 0.0f;
        const class CityMap* map = nullptr; // image de la ville, pour la minicarte
        float hour = 12.0f;
        bool dodging = false; // Luca esquive : les coups le ratent
    };
    // Ce que l'histoire demande au jeu. Remis a zero a chaque image.
    struct Wishes {
        bool lock = false;        // Luca ne bouge plus (dialogue, ecran noir)
        bool shot = false;        // camera de cinematique
        glm::vec3 eye{0.0f};
        glm::vec3 target{0.0f};
        bool move = false;        // deplacer Luca
        glm::vec3 to{0.0f};
        float yaw = 0.0f;
        bool car = false;         // poser une voiture
        std::string carModel;
        glm::vec3 carAt{0.0f};
        float carYaw = 0.0f;
        bool leaveCar = false;
        bool hit = false;         // Luca vient de prendre un coup
        bool face = false;        // Luca se tourne
        bool keepA = false;       // A sert a l'histoire, pas a sauter
        bool say = false;         // une phrase commence
        std::string voice;        // numero du fichier
        glm::vec3 voiceAt{0.0f};
        bool voiceFlat = false;   // telephone, television
        bool hush = false;        // la phrase est coupee
        std::string music;        // musique voulue par la mission, vide : le jeu choisit
        std::string weather;      // meteo imposee, vide : la ville choisit
        float hour = -1.0f;       // heure imposee au debut de la mission (21.5 : 21 h 30), -1 : libre
    };

    bool load(const mai::NavGraph* graph, const ClipSet* clips, std::vector<std::unique_ptr<Person>>* people, std::vector<CharacterModel*> extras);
    void shutdown();
    bool ready() const { return !missions_.empty(); }
    bool fresh() const { return fresh_; }           // nouvelle partie
    glm::vec3 savedPlace() const { return savedPlace_; }

    Wishes update(const Now& now);
    bool punch(const Now& now, float damage, bool finisher); // un coup de Luca arrive ; vrai s'il touche
    bool aim(const Now& now, float& yaw, float& away) const;  // l'adversaire a viser
    void threaten(const Now& now);   // Luca lance un coup : l'adversaire vise peut esquiver
    void hurtLuca(float amount);     // explosion, choc
    void draw(const Window& window, const Now& now) const;
    void boxes(std::vector<BoxInstance>& out) const; // marqueurs au sol
    void collect(std::vector<CharacterInstance*>& out) const;
    void animate(float seconds, const glm::vec3& camera); // personnages et adversaires
    void save(const glm::vec3& place) const;
    bool busy() const { return mission_ >= 0; }
    bool fighting() const;  // des adversaires debout
    bool start(const std::string& id); // lance une mission (essais)
    bool pilotDrives() const { return pilot_ && (stepNow().value("type", std::string()) == "drive" || stepNow().value("type", std::string()) == "escape"); }
    void pilot(bool on) { pilot_ = on; } // essai automatique
    std::string where() const;
    const std::string& objective() const { return objective_; }
    int step() const { return step_; }
    // Objets de mission (plateau...) : poses quelque part, ou dans les mains de Luca.
    struct Thing {
        std::string name;
        glm::vec3 place{0.0f};
        float yaw = 0.0f;
    };
    const std::vector<Thing>& things() const { return things_; }
    const std::string& carrying() const { return carrying_; }

private:
    using Json = nlohmann::json;
    struct Place {
        std::string name;
        std::string title;
        glm::vec3 center{0.0f};
        float yaw = 0.0f;
        std::map<std::string, glm::vec3> points;
        struct Room {
            glm::vec3 center{0.0f};
            glm::vec2 half{0.0f};
            float height = 3.0f;
        };
        std::vector<Room> rooms; // pieces d'une maison
    };
    // "reste_dedans" d'une mission : Luca doit rester dans la maison jusqu'a une etape.
    void keepInside(const Now& now, Wishes& wishes);
    std::string fenceText_; // remplace l'objectif quand Luca sort
    float outside_ = 0.0f;
    bool armed_ = false;    // Luca a deja ete dedans
    struct Line {
        std::string who;
        std::string text;
        std::string voice; // numero du fichier de voix
    };

    glm::vec3 point(const Json& item) const;         // "place" et "point" d'un objet JSON
    float heading(const Json& item) const;
    const Json& stepNow() const;
    void begin(int mission, const Now& now, Wishes& wishes);
    void enterStep(const Now& now, Wishes& wishes);
    void nextStep(const Now& now, Wishes& wishes);
    void finish(const Now& now, Wishes& wishes);
    void applyCast(const Json& list);
    void addFoes(const Json& list);
    void updateFoes(const Now& now, Wishes& wishes);
    void say(const Json& lines);
    bool talkOn(const Now& now, Wishes& wishes);     // vrai tant que le dialogue continue
    Person* find(const std::string& name);
    const Person* find(const std::string& name) const;
    void notify(const std::string& text);
    void handle(const Json& step); // "pick" et "drop" d'une etape finie
    std::vector<Thing> things_;
    std::string carrying_;
    void findWay(const Now& now);
    std::vector<int> open() const;                   // missions qu'on peut lancer
    void drawMap(const Window& window, const Now& now) const;

    const mai::NavGraph* graph_ = nullptr;
    const ClipSet* clips_ = nullptr;
    std::vector<std::unique_ptr<Person>>* people_ = nullptr;
    std::vector<CharacterModel*> extras_;
    std::vector<std::unique_ptr<Person>> foes_;
    std::vector<std::unique_ptr<Person>> spare_; // adversaires a reutiliser
    std::map<std::string, Place> places_;
    std::vector<Json> missions_;
    Json nothing_ = Json::object();

    int mission_ = -1;
    int step_ = 0;
    float stepTime_ = 0.0f;
    float hold_ = 0.0f;
    std::string objective_;
    bool hasTarget_ = false;
    glm::vec3 target_{0.0f};
    glm::vec3 guide_{0.0f}; // ou montrer l'objectif : la cible, ou l'escalier si elle est a un autre etage ("via")
    float radius_ = 2.0f;
    std::string prompt_;
    std::string hint_;
    float hintTime_ = 0.0f;
    std::vector<Line> lines_;
    std::size_t line_ = 0;
    float lineTime_ = 0.0f;
    bool told_ = false; // la voix de la phrase est lancee
    std::string missionText(const char* name) const;
    float skip_ = 0.0f;
    // Cinematique ("cine") : des plans, une camera qui glisse, des personnages qui marchent.
    int shot_ = 0;
    glm::vec3 lucaAt_{0.0f}; // ou est Luca (a pied ou en voiture)
    float shotTime_ = 0.0f;
    std::string captionWho_, caption_;
    void enterShot(const Json& shot, const Json& step, bool skipping);
    glm::vec3 spot(const Json& item, const Json& step) const;
    void walkPeople(float seconds);
    std::string black_;       // texte sur ecran noir
    float blackTime_ = 0.0f;
    float blackLength_ = 0.0f;
    std::string banner_;
    float bannerTime_ = 0.0f;
    std::vector<std::pair<std::string, float>> notes_;
    float pain_ = 0.0f;       // ecran rouge
    float health_ = 100.0f;
    float calm_ = 0.0f;       // temps sans coup recu
    float lost_ = 0.0f;       // temps depuis la defaite
    glm::vec3 from_{0.0f};    // debut d'une fuite
    std::vector<glm::vec2> way_;
    float wayTime_ = 0.0f;
    float clock_ = 0.0f;
    std::vector<std::string> done_;
    std::vector<std::string> contacts_;
    int money_ = 120;
    bool fresh_ = true;
    bool pilot_ = false;
    glm::vec3 savedPlace_{0.0f};
    unsigned seed_ = 7;
};

}
