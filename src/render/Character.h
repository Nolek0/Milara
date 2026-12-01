#pragma once

#include "render/Shader.h"

#include <glad/glad.h>
#include "physics/PhysicsWorld.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <vector>

namespace milara {

// Un os : au repos (pose en T) tous les os ont une rotation nulle.
struct Bone {
    std::string name;
    int parent = -1;
    glm::vec3 head{0.0f};
    glm::vec3 tail{0.0f};
};

// Pose d'un personnage : rotation de chaque os par rapport a son parent, et deplacement du bassin.
struct Pose {
    std::vector<glm::quat> turns;
    glm::vec3 hips{0.0f};
};

// Animations d'un fichier .anm (tools/make_anims.py), rangees par nom d'os.
class ClipSet {
public:
    struct Clip {
        std::string name;
        float fps = 30.0f;
        float speed = 0.0f; // vitesse au sol quand elle est jouee normalement, en m/s
        bool loop = true;
        int frames = 0;
        std::vector<glm::vec3> hips;  // par image, pour un bassin a hauteur 1
        std::vector<glm::quat> turns; // image * os
        float seconds() const { return fps > 0.0f ? static_cast<float>(frames) / fps : 0.0f; }
    };

    bool load(const std::string& path); // faux si absent ou abime
    const Clip* find(const std::string& name) const;
    const std::vector<std::string>& bones() const { return bones_; }
    const std::vector<Clip>& clips() const { return clips_; }

private:
    std::vector<std::string> bones_;
    std::vector<Clip> clips_;
};

// Modele d'un personnage (.prs) sur la carte graphique.
class CharacterModel {
public:
    bool load(const std::string& path);
    void shutdown();

    const std::vector<Bone>& bones() const { return bones_; }
    const std::vector<std::string>& morphs() const { return morphs_; }
    int bone(const std::string& name) const; // -1 si absent
    int morph(const std::string& name) const;
    float hipHeight() const { return hipHeight_; }
    int triangles(int level) const;
    bool loaded() const { return !lods_.empty(); }

    // Un bloc de matrices par os : position puis rotation, pretes pour le shader.
    void skin(const Pose& pose, std::vector<glm::mat4>& globals) const;

private:
    friend class CharacterInstance;
    struct Part {
        GLsizei start = 0;
        GLsizei count = 0;
        unsigned texture = 0;
        unsigned flags = 0;
        float rough = 0.6f;
    };
    struct Delta {
        unsigned vertex;
        float move[3];
    };
    struct Lod {
        GLuint vertexArray = 0;
        GLuint vertices = 0;
        GLuint indices = 0;
        int vertexCount = 0;
        int indexCount = 0;
        std::vector<Part> parts;
        std::vector<std::vector<Delta>> morphs;
    };

    std::vector<Bone> bones_;
    std::vector<std::string> morphs_;
    std::vector<GLuint> textures_;
    std::vector<Lod> lods_;
    float hipHeight_ = 1.0f;
};

// Un personnage place dans le monde.
class CharacterInstance {
public:
    void init(const CharacterModel* model);
    void shutdown();

    Pose pose;
    glm::mat4 transform{1.0f};
    std::vector<float> faces; // une valeur par forme du visage

    void update(const glm::vec3& camera, const glm::vec4* planes); // niveau de detail, matrices, visage
    int level() const { return level_; }
    void lowest(int level) { least_ = level; } // jamais plus detaille que ce niveau
    bool visible() const { return visible_; }
    bool shadowed() const { return shadowed_; }
    glm::vec3 center() const;
    bool bone(const char* name, glm::vec3& place) const; // place d'un os dans le monde
    void phone(std::vector<BoxInstance>& out) const; // un telephone dans la main la plus haute

    // Trois passes : opaque, cheveux decoupes, details fondus.
    enum class Pass { Solid, Cut, Blend, Shadow };
    void draw(const Shader& shader, Pass pass) const;
    const CharacterModel* model() const { return model_; }

private:
    const CharacterModel* model_ = nullptr;
    GLuint bones_ = 0;
    GLuint moves_ = 0;
    std::vector<glm::mat4> globals_;
    std::vector<glm::vec3> morphed_;
    std::vector<float> applied_;
    int level_ = 0;
    int least_ = 0;
    int movesLevel_ = -1;
    bool visible_ = true;
    bool shadowed_ = true; // assez pres pour que son ombre compte
    bool moving_ = false;
};

}
