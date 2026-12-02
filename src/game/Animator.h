#pragma once

#include "render/Character.h"

#include <string>
#include <vector>

namespace milara {

// Choisit et melange les animations d'un personnage, et fait vivre son visage et ses cheveux.
class Animator {
public:
    void init(const ClipSet* clips, CharacterModel* model, unsigned seed);

    // Deplacement : la vitesse melange attente, marche, trot, course et sprint.
    void move(float speed, bool onGround, bool crouched);
    void idle(const std::string& clip);                 // animation d'attente
    void play(const std::string& clip, float from = 0.0f); // une fois, par-dessus le reste
    void playWithin(const std::string& clip, float seconds); // une fois, dans cette duree
    void talk(bool on, float mouth = -1.0f) // mouth : ouverture d'apres la voix, -1 si on ne sait pas
    {
        talking_ = on;
        mouth_ = mouth;
    }
    void emotion(const std::string& name) { mood_ = name; }
    void carry(bool on) { if (on && !carry_) carryTime_ = 0.0f; carry_ = on; } // porte un plateau a deux mains
    float carrying() const { return carryAmount_; }

    // transform : place du personnage, pour l'elan des cheveux.
    void update(float seconds, const glm::mat4& transform, CharacterInstance& out, bool detailed);
    bool busy() const { return once_ != nullptr; }
    bool phone() const { return phone_ && shown_ < 0.3f && !once_; } // un telephone a la main
    void playFlat(const std::string& clip, float seconds) { playWithin(clip, seconds); flat_ = true; } // sans monter ni descendre

private:
    struct Cycle {
        const ClipSet::Clip* clip = nullptr;
        float speed = 0.0f; // vitesse ou cette animation est seule
        float shift = 0.0f; // decalage pour poser le meme pied en meme temps
    };
    struct Hair {
        int bone = -1;
        glm::vec3 place{0.0f};
        glm::vec3 speed{0.0f};
        bool started = false;
    };

    void sample(const ClipSet::Clip& clip, float time, Pose& out) const;
    void mix(Pose& into, const Pose& other, float amount) const;
    float phaseOf(const ClipSet::Clip& clip) const;
    void hair(float seconds, const glm::mat4& transform, Pose& pose);
    void face(float seconds, CharacterInstance& out);
    void carryPose(float seconds, Pose& pose);

    const ClipSet* clips_ = nullptr;
    CharacterModel* model_ = nullptr;
    std::vector<int> link_; // os de l'animation -> os du modele
    std::vector<Cycle> cycles_;
    std::vector<Hair> hairs_;
    const ClipSet::Clip* idle_ = nullptr;
    const ClipSet::Clip* air_ = nullptr;
    const ClipSet::Clip* crouchIdle_ = nullptr;
    const ClipSet::Clip* crouchWalk_ = nullptr;
    const ClipSet::Clip* once_ = nullptr;
    std::string mood_;
    bool phone_ = false;
    bool carry_ = false;
    float carryAmount_ = 0.0f;
    float carryTime_ = 0.0f;
    float mouth_ = -1.0f;
    bool flat_ = false;
    Pose work_;
    Pose other_;
    float speed_ = 0.0f;
    float shown_ = 0.0f; // vitesse lissee
    float phase_ = 0.0f;
    float idleTime_ = 0.0f;
    float airTime_ = 0.0f;
    float airAmount_ = 0.0f;
    float crouchAmount_ = 0.0f;
    float onceTime_ = 0.0f;
    float onceSpeed_ = 1.0f;
    float onceAmount_ = 0.0f;
    float blink_ = 1.0f;
    float clock_ = 0.0f;
    unsigned random_ = 1;
    bool ground_ = true;
    bool crouched_ = false;
    bool talking_ = false;
};

}
