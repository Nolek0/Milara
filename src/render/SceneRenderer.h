#pragma once

#include "render/Character.h"
#include "render/GpuPasses.h"
#include "render/Look.h"
#include "render/Graphics.h"
#include "render/InstancedMesh.h"
#include "render/Materials.h"
#include "render/Particles.h"
#include "render/Model.h"
#include "render/ModelStreamer.h"
#include "render/PostProcess.h"
#include "render/Shader.h"
#include "render/ShadowMap.h"

#include <map>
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
    unsigned instanceBuffer() const { return arenaBuffer_; }
    // Voitures garees de la ville (objets "v_...").
    std::size_t parkedCount() const { return parked_.size(); }
    int parkedModel(std::size_t i) const;
    const glm::mat4& parkedPlace(std::size_t i) const;
    void colorParked(std::size_t i, const glm::vec3& color);
    void hideParked(std::size_t i, bool hidden);
    void setLook(const Look& look) { look_ = look; }
    std::string passes() const { return passes_.text(); } // temps de la puce graphique par etape
    // Petits objets de la rue qui peuvent tomber : motos, velos, poubelles...
    struct Loose {
        int kind = 0;  // numero dans la liste donnee a looseNames
        int model = 0;
        std::size_t cell = 0;
        std::size_t item = 0;
        glm::mat4 place{1.0f};
        glm::vec3 low{0.0f};
        glm::vec3 high{0.0f};
    };
    void looseNames(const std::vector<std::string>& names) { looseNames_ = names; } // avant loadProps
    void looseAround(const glm::vec3& place, float within, std::vector<Loose>& out) const;
    void hideLoose(const Loose& item, bool hidden);
    bool parkedHidden(std::size_t i) const;
    // Morceaux de vehicules de l'image, et version de loin.
    // fade : 0 normal ; f > 0 garde la part f des pixels ; -f garde l'autre part (fondu entre deux versions).
    // lights : phares et feux allumes la nuit (voiture qui roule).
    void hero(const StaticModel& model, const glm::mat4& place, const glm::vec3& color, bool glass, float fade = 0.0f, bool lights = false);
    const StaticModel* propModel(int model) const; // un objet de la ville, pour le dessiner comme un vehicule
    // Une bosse sur les vehicules de cette image (monde) : centre, rayon, enfoncement.
    void dent(const glm::vec3& at, float radius, const glm::vec3& push);
    void far(int model, const glm::mat4& place, const glm::vec3& color, bool drawn, bool shadow, bool lights = false);
    bool sees(const glm::vec3& center, float radius) const;
    Particles& particles() { return particles_; }
    void setQuality(const Quality& quality) { quality_ = quality; }
    bool loadProps(const std::vector<std::string>& models, const std::vector<float>& ranges, const std::vector<std::string>& near,
        const std::string& file);
    // Objets en mouvement de cette image (voitures) : numero du modele d'objet, et place.
    // Charge et libere les morceaux autour de ce point. wait : attend que tout soit la.
    void stream(const glm::vec3& position, bool wait);
    // Interieurs : quand Luca est dans une maison, seul le lieu autour est charge et dessine,
    // le reste de la ville est libere (comme les interieurs des grands mondes ouverts).
    // Interieur (dedans_<lieu>) sous ce point ; margin agrandit ou retrecit la boite sur les cotes.
    bool indoorAt(const glm::vec3& position, float margin, std::string& name) const;
    void focus(const std::string& inside); // ne garde que cette maison et son jardin
    void unfocus();
    bool focused() const { return focus_; }
    bool inFocus(const glm::vec3& position, float radius = 0.0f) const;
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
        bool indoor = false; // interieur : pas d'ombre du soleil a projeter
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
    bool outside(const Placed& placed) const; // hors du lieu qu'on regarde
    bool focus_ = false;
    glm::vec3 focusLow_{0.0f};
    glm::vec3 focusHigh_{0.0f};
    std::string focusInside_; // dedans_<lieu>
    std::string focusPlace_;  // lieu_<lieu>
    void readSight(Sight& sight);
    void testSight(Sight& sight, const glm::vec3& center, const glm::vec3& half);
    void findNear(const glm::vec3& eye);
    void testHidden(const View& view);
    void gatherProps(const View& view);
    void gatherMoving(const View& view);
    void cull(const View& view, const std::vector<BoxInstance>& boxes);

    Shader surface_;
    Shader boxShader_; // boites et capsules, avec leurs aretes arrondies
    InstancedMesh sightCube_;
    std::vector<std::pair<Sight*, BoxInstance>> tests_;
    std::vector<BoxInstance> testBoxes_;
    std::vector<std::size_t> near_; // morceaux de ville autour de la camera
    glm::vec3 nearAt_{1.0e9f};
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
    GpuPasses passes_;
    std::vector<std::string> looseNames_;
    std::vector<int> propLoose_; // genre d'objet libre, -1 sinon
    std::vector<std::pair<glm::vec3, glm::vec3>> propBounds_;
    Look look_;
    Shader drops_;
    void drawDrops(const View& view);
    void light(Shader& shader, bool sheltered) const;
    std::vector<StaticModel> propFarModels_; // silhouettes, pour les voitures et les arbres au loin
    std::vector<std::vector<BoxInstance>> propFarVisible_;
    std::vector<bool> propLeafy_;
    std::vector<bool> propCar_;
    std::vector<std::vector<BoxInstance>> propNearVisible_;
    std::vector<std::vector<BoxInstance>> propVisible_;
    std::vector<std::vector<BoxInstance>> propCasters_[3]; // par distance : pres, milieu, loin
    struct Span {
        int visible = 0, visibleCount = 0;
        int near = 0, nearCount = 0;
        int far = 0, farCount = 0;
        int casters = 0, casterCount[3] = {}; // les ombres d'un niveau : du debut a casterCount
    };
    std::vector<Span> spans_;
    std::vector<BoxInstance> arena_; // toutes les places d'objets de l'image, envoyees d'un coup
    GLuint arenaBuffer_ = 0;
    void sendProps();
    Quality quality_;
    std::vector<PropCell> propCells_;
    std::map<std::pair<int, int>, std::size_t> propIndex_;
    std::vector<std::size_t> nearCells_;
    struct Moving {
        int model = 0;
        BoxInstance place;
        bool drawn = true;
        bool shadow = true;
    };
    std::vector<Moving> moving_;
    struct Hero {
        const StaticModel* model = nullptr;
        BoxInstance place;
        bool glass = false;
        int first = 0;
        bool fading = false;
    };
    float view_ = 450.0f; // distance de vue (Graphics::view)
    std::vector<Hero> heroes_;
    std::vector<glm::vec4> dentAt_, dentPush_; // 24 au plus, vides apres chaque image
    struct Bunch { // memes morceaux, dessines d'un coup
        const StaticModel* model = nullptr;
        int first = 0;
        int count = 0;
        bool glass = false;
        bool fading = false;
    };
    std::vector<Bunch> bunches_;
    std::vector<std::pair<std::size_t, std::size_t>> parked_; // carre, objet
    Particles particles_;
    Shader glassShader_;
    Shader fadeShader_; // voitures en plein fondu entre deux versions : seules a payer le "discard"
    float time_ = 0.0f;
    int triangles_ = 0;
    int drawn_ = 0;
    int hidden_ = 0;
    int frame_ = 0;
    bool prepass_ = true;
    Shader probe_;
    glm::vec4 planes_[6];
    // Lampadaires proches : ils eclairent la rue la nuit.
    static constexpr int kLamps = 12;
    int lampModel_ = -1;
    std::vector<std::pair<float, glm::vec3>> lampsNear_;
    glm::vec4 lamps_[kLamps]{};
    int lampCount_ = 0;
    void sendLamps(Shader& shader) const;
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
