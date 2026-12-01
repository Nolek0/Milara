#pragma once

#include "render/Character.h"
#include "render/Graphics.h"
#include "render/InstancedMesh.h"
#include "render/Materials.h"
#include "render/Model.h"
#include "render/ModelStreamer.h"
#include "render/PostProcess.h"
#include "render/Shader.h"
#include "render/ShadowMap.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace milara {

struct View {
    glm::mat4 projection{1.0f};
    glm::mat4 view{1.0f};
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, 1.0f};
};

// Dessine une image complete : ombres, boites, Luca, ciel, effets.
class SceneRenderer {
public:
    bool init(float characterRadius, float characterHeight);
    void shutdown();
    // Pose un modele de assets/models. Chaque fichier n'est charge qu'une fois.
    // range : distance d'affichage en metres, 0 = sans limite.
    bool addModel(const std::string& file, const glm::mat4& transform, float range = 0.0f);
    // Morceau de ville, limites connues d'avance. ground : carte du sol, vide sinon.
    bool addSector(const std::string& file, float range, const std::string& ground, const glm::vec3& low, const glm::vec3& high);
    // Objets repetes (arbres, lampadaires), tous en memoire, dessines pres de la camera.
    void setQuality(const Quality& quality) { quality_ = quality; }
    bool loadProps(const std::vector<std::string>& models, const std::vector<float>& ranges, const std::vector<std::string>& near,
        const std::string& file);
    // Objets en mouvement de cette image (voitures) : numero du modele d'objet, et place.
    void setMoving(const std::vector<std::pair<int, glm::mat4>>& places) { moving_ = places; }
    // Charge et libere les morceaux autour de ce point. wait : attend que tout soit la.
    void stream(const glm::vec3& position, bool wait);
    void draw(const View& view, const std::vector<BoxInstance>& boxes,
        const std::vector<BoxInstance>& characters, const std::vector<CharacterInstance*>& people, const Graphics& graphics,
        int outputWidth, int outputHeight, float scale);

    int visibleBoxes() const { return static_cast<int>(visible_.size()); }
    int visibleTriangles() const { return triangles_; } // modeles seulement
    int loadedModels() const { return loaded_; }
    int visibleModels() const { return drawn_; }
    int hiddenModels() const { return hidden_; } // caches par d'autres
    int renderWidth() const { return post_.renderWidth(); }
    int renderHeight() const { return post_.renderHeight(); }

private:
    // Ce qui est cache derriere les immeubles n'est pas dessine : la carte graphique
    // teste la boite englobante, le resultat sert a l'image suivante.
    struct Sight {
        GLuint query = 0;
        bool pending = false;
        bool hidden = false;
        int seen = -10; // derniere image dans le champ
    };

    struct Placed {
        Sight sight;
        std::string file;
        StaticModel model;
        std::vector<BoxInstance> all;
        std::vector<BoxInstance> visible;
        glm::vec3 center{0.0f};
        glm::vec3 low{0.0f};
        glm::vec3 high{0.0f};
        float radius = 0.0f;
        float range = 0.0f;
        std::string ground;
        GLuint map = 0;          // texture du sol
        glm::vec3 rect{0.0f};    // coin x, coin z, taille
        bool asked = false; // en cours de chargement
        bool broken = false;
        float distance = 0.0f; // du plus proche exemplaire visible
    };

    // Objets d'un carre de 64 m.
    struct PropCell {
        Sight sight;
        glm::vec2 center{0.0f};
        std::vector<std::pair<int, BoxInstance>> items; // modele, place
    };

    void unload(Placed& placed);
    void readSight(Sight& sight);
    void testSight(Sight& sight, const glm::vec3& center, const glm::vec3& half);
    void testHidden(const View& view);
    void gatherProps(const View& view);
    void gatherMoving(const View& view);
    void cull(const View& view, const std::vector<BoxInstance>& boxes);

    Shader surface_;
    Shader sky_;
    InstancedMesh cube_;
    InstancedMesh capsule_;
    ShadowMap shadows_;
    Materials materials_;
    std::vector<Placed> models_;
    std::vector<const Placed*> ordered_;
    std::vector<std::pair<const Placed*, glm::vec3>> shaders_; // ce qui peut faire de l'ombre cette image
    std::vector<std::pair<float, std::size_t>> wanted_;
    Shader groundShader_;
    Shader leafShader_; // feuilles decoupees
    Shader person_;
    Shader personShadow_;
    bool peopleReady_ = false;
    std::vector<StaticModel> propModels_;
    std::vector<float> propRanges_;
    float propFar_ = 0.0f;
    std::vector<StaticModel> propNear_; // versions detaillees, pour les objets proches
    std::vector<bool> propLeafy_;
    std::vector<std::vector<BoxInstance>> propNearVisible_;
    std::vector<std::vector<BoxInstance>> propVisible_;
    std::vector<std::vector<BoxInstance>> propCasters_[3]; // par distance : pres, milieu, loin
    struct Span {
        int visible = 0, visibleCount = 0;
        int near = 0, nearCount = 0;
        int casters = 0, casterCount[3] = {}; // les ombres d'un niveau : du debut a casterCount
    };
    std::vector<Span> spans_;
    std::vector<BoxInstance> arena_; // toutes les places d'objets de l'image, envoyees d'un coup
    GLuint arenaBuffer_ = 0;
    void sendProps();
    Quality quality_;
    std::vector<PropCell> propCells_;
    std::vector<std::pair<int, glm::mat4>> moving_;
    float time_ = 0.0f;
    int triangles_ = 0;
    int drawn_ = 0;
    int hidden_ = 0;
    int frame_ = 0;
    Shader probe_;
    glm::vec4 planes_[6];
    int loaded_ = 0;
    std::unique_ptr<ModelStreamer> streamer_;
    PostProcess post_;
    std::vector<std::pair<float, const BoxInstance*>> order_;
    std::vector<BoxInstance> visible_;
    GLuint emptyArray_ = 0;
    bool ready_ = false;
    bool shadowsReady_ = false;
};

}
