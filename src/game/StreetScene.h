#pragma once

#include "game/Animator.h"
#include "game/CityCollisions.h"
#include "game/CityLife.h"
#include "game/FollowCamera.h"
#include "game/Gameplay.h"
#include "game/Level.h"
#include "game/Player.h"
#include "game/Story.h"
#include "game/Vehicle.h"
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
    bool init(const Gameplay& gameplay);
    void shutdown();
    void restart(); // Luca et les caisses au depart
    void update(const Input& input, float seconds, Control control);
    void setQuality(const Quality& quality, int level);
    void draw(const Window& window, const Graphics& graphics, float scale);
    void drawHud(const Window& window, const FrameStats& stats) const; // objectifs, carte, dialogues
    void pilot() { story_.pilot(true); }
    std::string storyWhere() const { return story_.where(); }
    void startStory(const std::string& mission); // "" : partie normale
    void drawOverlay(const Window& window, const FrameStats& stats, const HudInfo& info) const;

private:
    void loadPeople();
    void goTo(const glm::vec3& place, float yaw);
    void drive(const Input& input, float seconds);
    void enterCar(const Input& input);
    Story::Now storyNow(const Input& input, float seconds);
    int carModel(const std::string& name) const;
    float groundAt(glm::vec3 from) const;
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
    std::vector<Vehicle> cars_; // voitures de Luca : missions et voitures prises
    int driven_ = -1;
    float lookAway_ = 0.0f;
    std::string carHint_;
    std::vector<std::pair<int, glm::mat4>> moving_;
    std::vector<std::unique_ptr<Person>> people_; // Luca en premier
    std::vector<CharacterInstance*> drawn_;
    bool crouched_ = false;
    int qualityLevel_ = 0;
    float punchIn_ = 0.0f;
    float lastSeconds_ = 0.0f;
    std::size_t pathIndex_ = 0;
    float pathTime_ = 0.0f; // depuis le depart du trajet
    float pointTime_ = 0.0f; // sur le point en cours
    float physicsMs_ = 0.0f;
};

}
