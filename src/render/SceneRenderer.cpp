#include "render/SceneRenderer.h"

#include "core/Log.h"
#include "core/Profile.h"
#include "platform/Paths.h"

#include <glm/gtc/matrix_transform.hpp>

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>

namespace milara {

namespace {
// Une voiture ou un arbre au loin : peu de facettes, mais la meme taille, les memes matieres et la meme lumiere.
ModelData silhouette(const ModelData& full, bool car)
{
    ModelData out;
    out.low = full.low;
    out.high = full.high;
    struct Paint {
        unsigned char r, g, b, layer;
        signed char sky;
    };
    const auto point = [&out](const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, const Paint& paint) {
        ModelData::Vertex v = {};
        for (int k = 0; k < 3; ++k) {
            v.position[k] = p[k];
            v.normal[k] = static_cast<signed char>(n[k] * 126.0f);
        }
        v.normal[3] = paint.sky;
        v.uv[0] = uv.x;
        v.uv[1] = uv.y;
        v.color[0] = paint.r;
        v.color[1] = paint.g;
        v.color[2] = paint.b;
        v.color[3] = paint.layer;
        out.vertices.push_back(v);
    };
    const auto face = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const Paint& paint) {
        const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        const unsigned first = static_cast<unsigned>(out.vertices.size());
        for (const glm::vec3& q : {a, b, c, d})
            point(q, n, {q.x + q.z, q.y}, paint);
        out.indices.insert(out.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    };
    // Tronc de pyramide : quatre cotes et un dessus.
    const auto frustum = [&](const glm::vec3& a, const glm::vec3& b, float inX0, float inX1, float inZ, const Paint& side, const Paint& top) {
        const glm::vec3 l0(a.x, a.y, a.z), l1(b.x, a.y, a.z), l2(b.x, a.y, b.z), l3(a.x, a.y, b.z);
        const glm::vec3 h0(a.x + inX0, b.y, a.z + inZ), h1(b.x - inX1, b.y, a.z + inZ), h2(b.x - inX1, b.y, b.z - inZ), h3(a.x + inX0, b.y, b.z - inZ);
        face(l0, h0, h1, l1, side);
        face(l1, h1, h2, l2, side);
        face(l2, h2, h3, l3, side);
        face(l3, h3, h0, l0, side);
        face(h0, h3, h2, h1, top);
    };
    const glm::vec3 size = full.high - full.low;
    if (car) {
        const Paint body{255, 255, 255, 72, 120}, glass{255, 255, 255, 73, 127}, black{18, 18, 18, 28, 100};
        const bool tall = size.y > 2.0f;
        const float belt = full.low.y + size.y * (tall ? 0.72f : 0.60f);
        const float skirt = full.low.y + size.y * 0.20f;
        // Bas de caisse noir et roues.
        frustum({full.low.x + size.x * 0.06f, full.low.y + 0.16f, full.low.z + 0.06f}, {full.high.x - size.x * 0.06f, skirt + 0.02f, full.high.z - 0.06f}, 0.0f, 0.0f, 0.0f, black, black);
        for (const float along : {0.20f, 0.81f}) {
            const float x = full.low.x + size.x * along;
            const float r = std::min(size.y * 0.21f, 0.5f);
            frustum({x - r, full.low.y, full.low.z + 0.02f}, {x + r, full.low.y + r * 1.8f, full.high.z - 0.02f}, r * 0.35f, r * 0.35f, 0.0f, black, black);
        }
        const float bend = full.low.y + size.y * 0.42f;
        frustum({full.low.x, skirt, full.low.z + 0.04f}, {full.high.x, bend, full.high.z - 0.04f}, -0.01f, -0.01f, -0.04f, body, body);
        frustum({full.low.x, bend, full.low.z}, {full.high.x, belt, full.high.z}, 0.05f, 0.16f, 0.07f, body, body);
        frustum({full.low.x + size.x * (tall ? 0.03f : 0.13f), belt, full.low.z + 0.10f}, {full.high.x - size.x * (tall ? 0.16f : 0.25f), full.high.y, full.high.z - 0.10f}, size.x * (tall ? 0.02f : 0.07f), size.x * 0.11f, 0.13f, glass, body);
        return out;
    }
    // Feuillage : teinte, matiere et lumiere moyennes du vrai, sur une boule a facettes douces.
    glm::vec3 color(0.0f);
    float count = 0.0f;
    float sky = 0.0f;
    float bottom = full.high.y;
    unsigned char layer = 27;
    Paint wood{217, 204, 189, 13, 127};
    for (const ModelData::Vertex& v : full.vertices) {
        if (v.color[3] != 27 && v.color[3] != 26) {
            wood = {v.color[0], v.color[1], v.color[2], v.color[3], v.normal[3]};
            continue;
        }
        layer = v.color[3];
        color += glm::vec3(v.color[0], v.color[1], v.color[2]);
        sky += static_cast<float>(v.normal[3]);
        count += 1.0f;
        bottom = std::min(bottom, v.position[1]);
    }
    count = std::max(count, 1.0f);
    color /= count;
    if (bottom > full.high.y - 0.3f)
        bottom = full.low.y + size.y * 0.3f;
    const Paint leaves{static_cast<unsigned char>(color.x), static_cast<unsigned char>(color.y), static_cast<unsigned char>(color.z), layer, static_cast<signed char>(sky / count)};
    const float tall = full.high.y - bottom;
    const glm::vec3 c((full.low.x + full.high.x) * 0.5f, bottom + tall * 0.45f, (full.low.z + full.high.z) * 0.5f);
    const bool narrow = tall > std::max(size.x, size.z) * 2.5f; // cypres
    const float wideX = size.x * 0.49f;
    const float wideZ = size.z * 0.49f;
    constexpr int kSides = 8;
    constexpr int kRings = 5;
    const float up[kRings] = {0.0f, 0.22f, 0.55f, 0.85f, 1.0f};
    const float round[kRings] = {0.45f, 0.92f, 1.0f, 0.66f, 0.10f};
    const float thin[kRings] = {0.75f, 1.0f, 0.85f, 0.45f, 0.04f};
    const unsigned first = static_cast<unsigned>(out.vertices.size());
    for (int ring = 0; ring < kRings; ++ring) {
        for (int k = 0; k <= kSides; ++k) {
            const float a = 6.2831853f * static_cast<float>(k % kSides) / kSides + (ring % 2 ? 0.39f : 0.0f);
            const float bump = 0.90f + 0.13f * std::sin(static_cast<float>(k % kSides) * 2.4f + static_cast<float>(ring) * 1.7f); // pas une boule parfaite
            const float w = (narrow ? thin[ring] : round[ring]) * bump;
            const glm::vec3 p(c.x + std::cos(a) * wideX * w, bottom + tall * up[ring], c.z + std::sin(a) * wideZ * w);
            const glm::vec3 n = glm::normalize((p - c) / glm::vec3(wideX, tall * 0.5f, wideZ));
            point(p, n, {static_cast<float>(k) * 0.45f, p.y * 0.6f}, leaves);
        }
    }
    for (unsigned ring = 0; ring + 1 < kRings; ++ring) {
        for (unsigned k = 0; k < kSides; ++k) {
            const unsigned q = first + ring * (kSides + 1) + k;
            const unsigned above = q + kSides + 1;
            out.indices.insert(out.indices.end(), {q, above, above + 1, q, above + 1, q + 1});
        }
    }
    const float trunk = std::max(size.y * 0.02f, 0.10f);
    frustum({c.x - trunk, full.low.y, c.z - trunk}, {c.x + trunk, bottom + 0.3f, c.z + trunk}, 0.02f, 0.02f, 0.02f, wood, wood);
    return out;
}

constexpr float kNear = 52.0f; // metres : en deca, les objets ont leur version detaillee
}

bool SceneRenderer::init(float characterRadius, float characterHeight)
{
    ready_ = surface_.load("box.vert", "box.frag", "#define MODEL\n") && boxShader_.load("box.vert", "box.frag")
        && groundShader_.load("box.vert", "box.frag", "#define MODEL\n#define GROUND\n")
        && leafShader_.load("box.vert", "box.frag", "#define MODEL\n#define LEAVES\n") && sky_.load("sky.vert", "sky.frag") && post_.init();
    if (!ready_)
        return false;
    shadowsReady_ = shadows_.init();
    if (!probe_.load("shadow.vert", "shadow.frag"))
        log::error("Test d'occlusion indisponible");
    if (!glassShader_.load("box.vert", "box.frag", "#define MODEL\n#define GLASS\n"))
        log::error("Vitres indisponibles");
    if (!fadeShader_.load("box.vert", "box.frag", "#define MODEL\n#define FADE\n"))
        log::error("Fondu des voitures indisponible");
    particles_.init();
    if (!drops_.load("rain.vert", "rain.frag"))
        log::error("Pluie indisponible");
    passes_.init();
    glGenBuffers(1, &arenaBuffer_);
    peopleReady_ = person_.load("person.vert", "person.frag") && personShadow_.load("person_shadow.vert", "shadow.frag");
    materials_.init(paths::asset("textures/materials.mta"));
    cube_.init(InstancedMesh::cube());
    sightCube_.init(InstancedMesh::cube());
    capsule_.init(InstancedMesh::capsule(characterRadius, characterHeight));
    glGenVertexArrays(1, &emptyArray_);
    return true;
}

void SceneRenderer::shutdown()
{
    streamer_.reset();
    surface_.destroy();
    boxShader_.destroy();
    groundShader_.destroy();
    leafShader_.destroy();
    glassShader_.destroy();
    particles_.shutdown();
    drops_.destroy();
    passes_.shutdown();
    sky_.destroy();
    person_.destroy();
    probe_.destroy();
    personShadow_.destroy();
    cube_.shutdown();
    sightCube_.shutdown();
    capsule_.shutdown();
    for (Placed& placed : models_)
        unload(placed);
    models_.clear();
    for (StaticModel& model : propModels_)
        model.shutdown();
    propModels_.clear();
    for (StaticModel& model : propNear_)
        model.shutdown();
    for (StaticModel& model : propFarModels_)
        model.shutdown();
    propFarModels_.clear();
    propNear_.clear();
    propCells_.clear();
    materials_.shutdown();
    shadows_.shutdown();
    post_.shutdown();
    glDeleteVertexArrays(1, &emptyArray_);
    glDeleteBuffers(1, &arenaBuffer_);
    arenaBuffer_ = 0;
    emptyArray_ = 0;
    ready_ = false;
}

bool SceneRenderer::addModel(const std::string& file, const glm::mat4& transform, float range)
{
    auto found = std::find_if(models_.begin(), models_.end(), [&](const Placed& p) { return p.file == file; });
    if (found == models_.end()) {
        Placed placed;
        placed.file = file;
        placed.range = range;
        glm::vec3 low;
        glm::vec3 high;
        const std::string path = paths::asset("models/" + file);
        if (!ModelData::bounds(path, low, high))
            return false;
        placed.center = (low + high) * 0.5f;
        placed.radius = glm::length(high - low) * 0.5f;
        if (range <= 0.0f) { // toujours visible : charge tout de suite
            ModelData data;
            if (!data.load(path))
                return false;
            placed.model.init(data);
        }
        models_.push_back(std::move(placed));
        found = models_.end() - 1;
    }
    found->all.push_back({transform, {1.0f, 1.0f, 1.0f, static_cast<float>(Material::Textured)}});
    return true;
}

void SceneRenderer::stream(const glm::vec3& position, bool wait)
{
    constexpr float kAhead = 60.0f;  // demande avant d'en avoir besoin
    constexpr float kKeep = 140.0f;  // garde un peu apres, pour ne pas hesiter
    constexpr int kUploads = 2;      // envois a la carte graphique par image
    constexpr int kWaiting = 6;      // lectures en attente au plus
    if (!streamer_)
        streamer_ = std::make_unique<ModelStreamer>();

    const auto distance = [&](const Placed& placed) {
        float best = 1.0e9f;
        for (const BoxInstance& item : placed.all)
            best = std::min(best, glm::length(glm::vec3(item.transform * glm::vec4(placed.center, 1.0f)) - position));
        return best - placed.radius;
    };
    const Uint32 start = SDL_GetTicks();
    for (;;) {
        ModelStreamer::Result result;
        for (int i = 0; (wait || i < kUploads) && streamer_->take(result); ++i) {
            const bool heavy = result.data && result.data->vertices.size() > 6000u;
            Placed& placed = models_[result.index];
            placed.asked = false;
            placed.broken = !result.data;
            if (result.data && !placed.model.loaded())
                placed.model.init(*result.data);
            if (result.data && result.ground && !placed.map) {
                const GLsizei size = result.ground->size;
                glGenTextures(1, &placed.map);
                glBindTexture(GL_TEXTURE_2D, placed.map);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, result.ground->bytes.data());
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glBindTexture(GL_TEXTURE_2D, 0);
                placed.rect = {result.ground->x, result.ground->z, result.ground->span};
            }
            if (heavy && !wait)
                break; // un gros morceau par image : pas d'a-coup
        }
        if (!wait && frame_ % 3 != 0)
            return; // parcourir tous les morceaux une image sur trois suffit
        int waiting = 0;
        int missing = 0;
        loaded_ = 0;
        std::vector<std::pair<float, std::size_t>>& wanted = wanted_;
        wanted.clear();
        for (std::size_t i = 0; i < models_.size(); ++i) {
            Placed& placed = models_[i];
            if (focus_ && outside(placed)) { // dans une maison : le reste de la ville est libere
                if (placed.model.loaded())
                    unload(placed);
            } else if (placed.range <= 0.0f) { // toujours la, sauf dans une maison : on le recharge en sortant
                if (!placed.model.loaded() && !placed.broken) {
                    ++missing;
                    if (!placed.asked)
                        wanted.emplace_back(0.0f, i);
                }
            } else {
                const float away = distance(placed);
                if (placed.model.loaded() && away > placed.range + kKeep)
                    unload(placed);
                else if (!placed.model.loaded() && !placed.broken && away < placed.range + kAhead) {
                    ++missing;
                    if (!placed.asked)
                        wanted.emplace_back(away, i);
                }
            }
            waiting += placed.asked ? 1 : 0;
            loaded_ += placed.model.loaded() ? 1 : 0;
        }
        std::sort(wanted.begin(), wanted.end());
        for (const auto& item : wanted) {
            if (!wait && waiting >= kWaiting)
                break;
            models_[item.second].asked = true;
            streamer_->request(item.second, paths::asset("models/" + models_[item.second].file),
                models_[item.second].ground.empty() ? std::string() : paths::asset("models/" + models_[item.second].ground));
            ++waiting;
        }
        if (!wait || missing == 0 || SDL_GetTicks() - start > 20000)
            return;
        SDL_Delay(2);
    }
}

bool SceneRenderer::addSector(
    const std::string& file, float range, const std::string& ground, const glm::vec3& low, const glm::vec3& high)
{
    Placed placed;
    placed.file = file;
    placed.range = range;
    placed.indoor = file.find("dedans_") != std::string::npos;
    placed.ground = ground;
    placed.low = low;
    placed.high = high;
    placed.center = (low + high) * 0.5f;
    placed.radius = glm::length(high - low) * 0.5f;
    if (range <= 0.0f) {
        ModelData data;
        if (!data.load(paths::asset("models/" + file)))
            return false;
        placed.model.init(data);
    }
    placed.all.push_back({glm::mat4(1.0f), {1.0f, 1.0f, 1.0f, static_cast<float>(Material::Textured)}});
    models_.push_back(std::move(placed));
    return true;
}

bool SceneRenderer::inFocus(const glm::vec3& position, float radius) const
{
    if (!focus_)
        return true;
    const glm::vec3 nearest = glm::clamp(position, focusLow_, focusHigh_);
    return glm::length(nearest - position) <= radius;
}

bool SceneRenderer::outside(const Placed& placed) const
{
    if (!focus_)
        return false;
    if (placed.file == focusInside_ || placed.file == focusPlace_)
        return false; // la maison et son jardin
    if (placed.high != placed.low) // morceau de ville, sol, lointain, mer : tout est libere
        return true;
    for (const BoxInstance& item : placed.all) {
        if (inFocus(glm::vec3(item.transform * glm::vec4(placed.center, 1.0f)), placed.radius))
            return false;
    }
    return true;
}

bool SceneRenderer::indoorAt(const glm::vec3& position, float margin, std::string& name) const
{
    for (const Placed& placed : models_) {
        // en hauteur, un peu de marge : les pieds de Luca touchent le sol de la cave, en bas de la boite
        const glm::vec3 below(margin, 1.5f, margin), above(margin, 0.5f, margin);
        if (!placed.indoor || glm::any(glm::lessThan(position, placed.low - below)) || glm::any(glm::greaterThan(position, placed.high + above)))
            continue;
        name = placed.file;
        return true;
    }
    return false;
}

void SceneRenderer::focus(const std::string& inside)
{
    // Comme les interieurs des anciens jeux en ville ouverte : seule la maison
    // (et son jardin, lieu_<nom> pour dedans_<nom>) reste en memoire.
    focus_ = true;
    focusInside_ = inside;
    focusPlace_ = inside;
    focusPlace_.replace(focusPlace_.find("dedans_"), 7, "lieu_");
    focusLow_ = glm::vec3(1.0e9f);
    focusHigh_ = glm::vec3(-1.0e9f);
    for (Placed& placed : models_) {
        if (placed.file == focusInside_ || placed.file == focusPlace_) {
            focusLow_ = glm::min(focusLow_, placed.low - glm::vec3(1.0f, 1.5f, 1.0f));
            focusHigh_ = glm::max(focusHigh_, placed.high + glm::vec3(1.0f, 1.0f, 1.0f));
        }
    }
    int freed = 0;
    for (Placed& placed : models_) { // libere tout de suite, l'ecran est noir
        if (placed.model.loaded() && outside(placed)) {
            unload(placed);
            ++freed;
        }
    }
    nearAt_ = glm::vec3(1.0e9f);
    log::info("Interieur %s : %d morceaux de ville liberes", inside.c_str(), freed);
}

void SceneRenderer::unfocus()
{
    focus_ = false;
    focusInside_.clear();
    focusPlace_.clear();
    nearAt_ = glm::vec3(1.0e9f);
}

void SceneRenderer::unload(Placed& placed)
{
    placed.model.shutdown();
    glDeleteTextures(1, &placed.map);
    placed.map = 0;
}

bool SceneRenderer::loadProps(
    const std::vector<std::string>& models, const std::vector<float>& ranges, const std::vector<std::string>& near, const std::string& file)
{
    constexpr float kCell = 64.0f;
    for (const std::string& name : models) {
        ModelData data;
        if (!data.load(paths::asset("models/" + name)))
            return false;
        StaticModel model;
        model.init(data);
        propModels_.push_back(model);
        propBounds_.emplace_back(data.low, data.high);
        int kind = -1;
        for (std::size_t k = 0; k < looseNames_.size() && kind < 0; ++k) {
            if (name.find("objet_" + looseNames_[k]) != std::string::npos)
                kind = static_cast<int>(k);
        }
        propLoose_.push_back(kind);
        StaticModel far;
        const bool car = name.find("objet_v_") != std::string::npos;
        if (car || name.find("objet_arbre") != std::string::npos || name.find("objet_cypres") != std::string::npos)
            far.init(silhouette(data, car));
        propFarModels_.push_back(far);
    }
    propFarVisible_.resize(propModels_.size());
    propNear_.resize(propModels_.size());
    propLeafy_.resize(propModels_.size(), false);
    for (const std::string& name : models)
        propCar_.push_back(name.find("objet_v_") != std::string::npos);
    propNearVisible_.resize(propModels_.size());
    for (std::size_t i = 0; i < std::min(near.size(), propNear_.size()); ++i) {
        ModelData data;
        if (near[i].empty() || !data.load(paths::asset("models/" + near[i])))
            continue;
        propNear_[i].init(data);
        propLeafy_[i] = std::any_of(data.vertices.begin(), data.vertices.end(), [](const ModelData::Vertex& v) { return v.color[3] == 26; });
    }
    propRanges_ = ranges;
    for (std::size_t i = 0; i < models.size(); ++i) {
        if (models[i].find("objet_lampe") != std::string::npos)
            lampModel_ = static_cast<int>(i);
    }
    propRanges_.resize(propModels_.size(), 150.0f);
    for (std::size_t i = 0; i < propRanges_.size(); ++i) {
        // Grace aux silhouettes, voitures et arbres se voient de bien plus loin.
        propRanges_[i] = propFarModels_[i].loaded() ? (propCar_[i] ? 330.0f : 460.0f) : std::clamp(propRanges_[i] * 1.6f, 125.0f, std::max(propRanges_[i], 260.0f));
        propFar_ = std::max(propFar_, propRanges_[i]);
    }
    propVisible_.resize(propModels_.size());
    for (auto& lists : propCasters_)
        lists.resize(propModels_.size());
    spans_.resize(propModels_.size());
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        propModels_[i].share(arenaBuffer_);
        if (propNear_[i].loaded())
            propNear_[i].share(arenaBuffer_);
        if (propFarModels_[i].loaded())
            propFarModels_[i].share(arenaBuffer_);
    }
    std::ifstream stream(paths::asset("models/" + file), std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[2] = {}; // version, nombre de modeles
    if (!stream.read(magic, 4) || !stream.read(reinterpret_cast<char*>(head), sizeof(head))
        || std::memcmp(magic, "MILP", 4) != 0 || head[0] != 1 || head[1] != propModels_.size()) {
        log::error("Objets illisibles : %s", file.c_str());
        return false;
    }
    std::map<std::pair<int, int>, std::size_t>& cells = propIndex_;
    for (std::uint32_t m = 0; m < head[1]; ++m) {
        std::uint32_t count = 0;
        if (!stream.read(reinterpret_cast<char*>(&count), sizeof(count)) || count > 1000000u)
            return false;
        std::vector<float> values(static_cast<std::size_t>(count) * 5); // x, y, z, angle, taille
        if (count > 0 && !stream.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(float))))
            return false;
        if (models[m].find("objet_passant") != std::string::npos)
            continue; // l'IA s'occupe des passants debout
        for (std::uint32_t i = 0; i < count; ++i) {
            const float* v = &values[static_cast<std::size_t>(i) * 5];
            const std::pair<int, int> key(static_cast<int>(std::floor(v[0] / kCell)), static_cast<int>(std::floor(v[2] / kCell)));
            const auto found = cells.emplace(key, propCells_.size());
            if (found.second) {
                propCells_.emplace_back();
                propCells_.back().center = {(static_cast<float>(key.first) + 0.5f) * kCell, (static_cast<float>(key.second) + 0.5f) * kCell};
            }
            glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), {v[0], v[1], v[2]}), v[3], glm::vec3(0, 1, 0));
            place = glm::scale(place, glm::vec3(v[4]));
            if (models[m].find("objet_v_") != std::string::npos)
                parked_.emplace_back(found.first->second, propCells_[found.first->second].items.size());
            propCells_[found.first->second].items.push_back({static_cast<int>(m), {place, {1.0f, 1.0f, 1.0f, static_cast<float>(Material::Textured)}}});
        }
    }
    return true;
}

// Les objets proches et devant la camera, et ceux qui font de l'ombre autour.
void SceneRenderer::gatherProps(const View& view)
{
    constexpr float kShade = 72.0f;
    constexpr float kShadeRange = 79.0f; // les tout petits objets ne font pas d'ombre
    for (std::vector<BoxInstance>& list : propVisible_)
        list.clear();
    for (auto& lists : propCasters_) {
        for (std::vector<BoxInstance>& list : lists)
            list.clear();
    }
    for (std::vector<BoxInstance>& list : propNearVisible_)
        list.clear();
    for (std::vector<BoxInstance>& list : propFarVisible_)
        list.clear();
    const glm::vec2 eye(view.position.x, view.position.z);
    const glm::vec2 forward = glm::normalize(glm::vec2(view.forward.x, view.forward.z) + glm::vec2(1e-5f));
    const float near = kNear * quality_.detail;
    nearCells_.clear(); // seulement les carres autour, la ville est grande
    const int reach = static_cast<int>((propFar_ + 46.0f) / 64.0f) + 1;
    const int ex = static_cast<int>(std::floor(eye.x / 64.0f));
    const int ez = static_cast<int>(std::floor(eye.y / 64.0f));
    for (int x = ex - reach; x <= ex + reach; ++x) {
        for (auto it = propIndex_.lower_bound({x, ez - reach}); it != propIndex_.end() && it->first.first == x && it->first.second <= ez + reach; ++it)
            nearCells_.push_back(it->second);
    }
    lampsNear_.clear();
    const bool night = look_.night > 0.01f;
    for (const std::size_t cellIndex : nearCells_) {
        PropCell& propCell = propCells_[cellIndex];
        const glm::vec2 to = propCell.center - eye;
        if (night && glm::length(to) < 110.0f) {
            for (const auto& item : propCell.items) {
                if (item.first != lampModel_)
                    continue;
                const glm::vec3 head(item.second.transform * glm::vec4(1.3f, 5.8f, 0.0f, 1.0f));
                const glm::vec2 at = glm::vec2(head.x, head.z) - eye;
                const float d = glm::length(at);
                // devant la camera d'abord : une lampe derriere n'eclaire que ce qu'on ne voit pas
                if (d < 75.0f && (focus_ ? inFocus(head, 3.0f) : true))
                    lampsNear_.emplace_back(d - 0.6f * glm::dot(at, forward) * (d < 18.0f ? 0.0f : 1.0f), head);
            }
        }
        const float away = glm::length(to) - 46.0f;
        if (away > propFar_)
            continue;
        bool ahead = glm::dot(to, forward) > -55.0f;
        if (ahead) { // hors du champ, ou cache derriere un immeuble
            const glm::vec3 middle(propCell.center.x, view.position.y + 2.0f, propCell.center.y);
            for (const glm::vec4& plane : planes_)
                ahead = ahead && glm::dot(glm::vec3(plane), middle) + plane.w > -56.0f;
        }
        readSight(propCell.sight);
        if (ahead && propCell.sight.hidden && propCell.sight.seen >= frame_ - 1)
            ahead = false;
        if (away <= propFar_ && glm::dot(to, forward) > -55.0f)
            propCell.sight.seen = frame_;
        if (!ahead && away > kShade)
            continue;
        for (const auto& item : propCell.items) {
            if (item.second.color.a < 0.0f)
                continue; // remplace par un vehicule du jeu
            const glm::vec3 p(item.second.transform[3]);
            if (focus_ && !inFocus(p, 3.0f))
                continue;
            const float d = glm::length(glm::vec2(p.x, p.z) - eye);
            const float range = std::min(propRanges_[static_cast<std::size_t>(item.first)] * quality_.distance, view_ * 1.2f);
            if (ahead && d < range && glm::dot(glm::vec2(p.x, p.z) - eye, forward) > -6.0f) {
                const std::size_t m = static_cast<std::size_t>(item.first);
                std::vector<BoxInstance>& list = d < (propCar_[m] ? near * 0.80f : near) && propNear_[m].loaded() ? propNearVisible_[m] : d > (propCar_[m] ? 150.0f : 120.0f) && propFarModels_[m].loaded() ? propFarVisible_[m] : propVisible_[m];
                list.push_back(item.second);
                const float grow = (range - d) / (range * 0.10f); // grandit en arrivant, au lieu d'apparaitre d'un coup
                if (grow < 1.0f) {
                    const float size = std::max(grow * (2.0f - grow), 0.02f);
                    for (int axis = 0; axis < 3; ++axis)
                        list.back().transform[axis] *= size;
                }
            }
            if (d < kShade * quality_.distance * (range > 100.0f ? 1.0f : 0.5f) && range > kShadeRange)
                propCasters_[d < 27.0f ? 0 : d < 80.0f ? 1 : 2][static_cast<std::size_t>(item.first)].push_back(item.second);
        }
    }
    const std::size_t count = std::min<std::size_t>(lampsNear_.size(), static_cast<std::size_t>(quality_.detail < 0.7f ? kLamps / 2 : kLamps));
    std::partial_sort(lampsNear_.begin(), lampsNear_.begin() + static_cast<std::ptrdiff_t>(count), lampsNear_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    lampCount_ = static_cast<int>(count);
    for (std::size_t i = 0; i < count; ++i)
        lamps_[i] = glm::vec4(lampsNear_[i].second, 1.0f);
}

// Les voitures qui roulent rejoignent les objets de la ville.
void SceneRenderer::sendLamps(Shader& shader) const
{
    shader.set("uLampCount", lampCount_);
    if (lampCount_ > 0)
        shader.set("uLamps", lamps_, lampCount_);
}

void SceneRenderer::gatherMoving(const View& view)
{
    for (const Moving& item : moving_) {
        const std::size_t m = static_cast<std::size_t>(item.model);
        if (item.model < 0 || m >= propModels_.size() || !inFocus(glm::vec3(item.place.transform[3]), 3.0f))
            continue;
        const float away = glm::length(glm::vec3(item.place.transform[3]) - view.position);
        if (item.drawn)
            (away < kNear * 0.6f && propNear_[m].loaded() && !propCar_[m] ? propNearVisible_[m] : propVisible_[m]).push_back(item.place);
        if (item.shadow)
            propCasters_[away < 27.0f ? 0 : 1][m].push_back(item.place);
    }
    moving_.clear();
}

int SceneRenderer::parkedModel(std::size_t i) const
{
    return propCells_[parked_[i].first].items[parked_[i].second].first;
}

const glm::mat4& SceneRenderer::parkedPlace(std::size_t i) const
{
    return propCells_[parked_[i].first].items[parked_[i].second].second.transform;
}

void SceneRenderer::colorParked(std::size_t i, const glm::vec3& color)
{
    glm::vec4& c = propCells_[parked_[i].first].items[parked_[i].second].second.color;
    c = glm::vec4(color, c.a);
}

void SceneRenderer::hideParked(std::size_t i, bool hidden)
{
    glm::vec4& c = propCells_[parked_[i].first].items[parked_[i].second].second.color;
    c.a = hidden ? -1.0f : static_cast<float>(Material::Textured);
}

void SceneRenderer::looseAround(const glm::vec3& place, float within, std::vector<Loose>& out) const
{
    out.clear();
    const int reach = static_cast<int>(within / 64.0f) + 1;
    const int cx = static_cast<int>(std::floor(place.x / 64.0f));
    const int cz = static_cast<int>(std::floor(place.z / 64.0f));
    for (int x = cx - reach; x <= cx + reach; ++x) {
        for (int z = cz - reach; z <= cz + reach; ++z) {
            const auto found = propIndex_.find({x, z});
            if (found == propIndex_.end())
                continue;
            const PropCell& cell = propCells_[found->second];
            for (std::size_t i = 0; i < cell.items.size(); ++i) {
                const std::size_t m = static_cast<std::size_t>(cell.items[i].first);
                const BoxInstance& box = cell.items[i].second;
                if (propLoose_[m] < 0 || box.color.a < 0.0f || glm::length(glm::vec3(box.transform[3]) - place) > within)
                    continue;
                out.push_back({propLoose_[m], cell.items[i].first, found->second, i, box.transform, propBounds_[m].first, propBounds_[m].second});
            }
        }
    }
}

void SceneRenderer::hideLoose(const Loose& item, bool hidden)
{
    propCells_[item.cell].items[item.item].second.color.a = hidden ? -1.0f : static_cast<float>(Material::Textured);
}

bool SceneRenderer::parkedHidden(std::size_t i) const
{
    return propCells_[parked_[i].first].items[parked_[i].second].second.color.a < 0.0f;
}

void SceneRenderer::hero(const StaticModel& model, const glm::mat4& place, const glm::vec3& color, bool glass, float fade, bool lights)
{
    if (!model.loaded() || fade >= 1.0f || fade <= -1.0f)
        return; // fade a 1 : invisible
    Hero h{&model, {place, glm::vec4(color, static_cast<float>(Material::Textured) + (lights ? 0.25f : 0.0f))}, glass, 0, fade != 0.0f};
    h.place.transform[0][3] = fade;
    heroes_.push_back(h);
}

const StaticModel* SceneRenderer::propModel(int model) const
{
    return model >= 0 && static_cast<std::size_t>(model) < propModels_.size() ? &propModels_[static_cast<std::size_t>(model)] : nullptr;
}

void SceneRenderer::dent(const glm::vec3& at, float radius, const glm::vec3& push)
{
    if (dentAt_.size() < 24) {
        dentAt_.emplace_back(at, radius);
        dentPush_.emplace_back(push, 0.0f);
    }
}

void SceneRenderer::far(int model, const glm::mat4& place, const glm::vec3& color, bool drawn, bool shadow, bool lights)
{
    moving_.push_back({model, {place, glm::vec4(color, static_cast<float>(Material::Textured) + (lights ? 0.25f : 0.0f))}, drawn, shadow});
}

bool SceneRenderer::sees(const glm::vec3& center, float radius) const
{
    for (const glm::vec4& plane : planes_) {
        if (glm::dot(glm::vec3(plane), center) + plane.w < -radius)
            return false;
    }
    return true;
}

void SceneRenderer::sendProps()
{
    arena_.clear();
    const auto add = [this](const std::vector<BoxInstance>& list) {
        const int first = static_cast<int>(arena_.size());
        arena_.insert(arena_.end(), list.begin(), list.end());
        return first;
    };
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        Span& span = spans_[i];
        span.visible = add(propVisible_[i]);
        span.visibleCount = static_cast<int>(propVisible_[i].size());
        span.near = add(propNearVisible_[i]);
        span.nearCount = static_cast<int>(propNearVisible_[i].size());
        span.far = add(propFarVisible_[i]);
        span.farCount = static_cast<int>(propFarVisible_[i].size());
        span.casters = static_cast<int>(arena_.size());
        int total = 0;
        for (int level = 0; level < 3; ++level) {
            add(propCasters_[level][i]);
            total += static_cast<int>(propCasters_[level][i].size());
            span.casterCount[level] = total;
        }
    }
    // Les morceaux de vehicules, regroupes par modele.
    std::stable_sort(heroes_.begin(), heroes_.end(), [](const Hero& a, const Hero& b) {
        return a.glass != b.glass ? b.glass : a.fading != b.fading ? b.fading : a.model < b.model;
    });
    bunches_.clear();
    for (const Hero& hero : heroes_) {
        if (bunches_.empty() || bunches_.back().model != hero.model || bunches_.back().glass != hero.glass || bunches_.back().fading != hero.fading)
            bunches_.push_back({hero.model, static_cast<int>(arena_.size()), 0, hero.glass, hero.fading});
        ++bunches_.back().count;
        arena_.push_back(hero.place);
    }
    heroes_.clear();
    if (arena_.empty())
        return;
    glBindBuffer(GL_ARRAY_BUFFER, arenaBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(arena_.size() * sizeof(BoxInstance)), arena_.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void SceneRenderer::readSight(Sight& sight)
{
    if (!sight.pending)
        return;
    GLuint ready = 0;
    glGetQueryObjectuiv(sight.query, GL_QUERY_RESULT_AVAILABLE, &ready);
    if (!ready)
        return;
    GLuint any = 1;
    glGetQueryObjectuiv(sight.query, GL_QUERY_RESULT, &any);
    sight.hidden = any == 0;
    sight.pending = false;
}

void SceneRenderer::testSight(Sight& sight, const glm::vec3& center, const glm::vec3& half)
{
    if (sight.pending)
        return;
    if (!sight.query)
        glGenQueries(1, &sight.query);
    tests_.push_back({&sight, {glm::scale(glm::translate(glm::mat4(1.0f), center), half), glm::vec4(1.0f)}});
}

// Apres le decor opaque : les boites des morceaux, sans rien ecrire a l'ecran.
void SceneRenderer::testHidden(const View& view)
{
    probe_.use();
    probe_.set("uViewProjection", view.projection * view.view);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    int tests = 0;
    tests_.clear();
    for (const std::size_t index : near_) {
        Placed& placed = models_[index];
        if (placed.range <= 0.0f || placed.sight.seen != frame_ || !placed.model.loaded() || placed.all.size() != 1)
            continue;
        const glm::vec3 half = (placed.high - placed.low) * 0.5f + glm::vec3(2.0f);
        const glm::vec3 to = glm::abs(view.position - placed.center) - half;
        if (std::max({to.x, to.y, to.z}) < 10.0f) { // la camera est dedans ou tout pres
            placed.sight.hidden = false;
            continue;
        }
        // Un morceau cache est reteste une image sur trois, un morceau visible une sur seize.
        if ((frame_ + static_cast<int>(index)) % (placed.sight.hidden ? 3 : 16) != 0)
            continue;
        if (++tests > 26)
            break;
        testSight(placed.sight, placed.center, half);
    }
    for (const std::size_t cellIndex : nearCells_) {
        PropCell& cell = propCells_[cellIndex];
        if (cell.sight.seen != frame_)
            continue;
        const glm::vec3 center(cell.center.x, 7.0f, cell.center.y);
        const glm::vec3 half(35.0f, 9.0f, 35.0f);
        const glm::vec3 to = glm::abs(view.position - center) - half;
        if (std::max(to.x, to.z) < 10.0f) {
            cell.sight.hidden = false;
            continue;
        }
        if ((frame_ + static_cast<int>(&cell - propCells_.data())) % (cell.sight.hidden ? 4 : 16) != 0)
            continue;
        if (++tests > 40)
            break;
        testSight(cell.sight, center, half);
    }
    if (!tests_.empty()) {
        testBoxes_.clear();
        for (const auto& item : tests_)
            testBoxes_.push_back(item.second);
        sightCube_.load(testBoxes_);
        for (std::size_t i = 0; i < tests_.size(); ++i) {
            glBeginQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, tests_[i].first->query);
            sightCube_.drawOne(static_cast<int>(i));
            glEndQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE);
            tests_[i].first->pending = true;
        }
        glBindVertexArray(0);
    }
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// La ville a des milliers de morceaux : on ne parcourt que ceux des environs.
void SceneRenderer::findNear(const glm::vec3& eye)
{
    if (frame_ % 10 != 0 && glm::length(eye - nearAt_) < 12.0f)
        return;
    nearAt_ = eye;
    near_.clear();
    for (std::size_t i = 0; i < models_.size(); ++i) {
        Placed& placed = models_[i];
        if (focus_ && outside(placed)) {
            placed.visible.clear();
            continue;
        }
        bool close = placed.range <= 0.0f || placed.all.size() > 1;
        close = close || (placed.model.loaded() && glm::length(placed.center - eye) < placed.radius + std::min(placed.range, 1000.0f) + 30.0f);
        if (close)
            near_.push_back(i);
        else
            placed.visible.clear();
    }
}

void SceneRenderer::cull(const View& view, const std::vector<BoxInstance>& boxes)
{
    // Les 6 plans de ce que voit la camera.
    const glm::mat4 m = glm::transpose(view.projection * view.view);
    glm::vec4 planes[6] = {m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[3] + m[2], m[3] - m[2]};
    for (glm::vec4& plane : planes)
        plane /= glm::length(glm::vec3(plane));
    hidden_ = 0;

    triangles_ = 0;
    drawn_ = 0;
    ordered_.clear();
    for (const std::size_t index : near_) {
        Placed& placed = models_[index];
        placed.visible.clear();
        placed.distance = 1.0e9f;
        for (const BoxInstance& item : placed.all) {
            if (!placed.model.loaded())
                break;
            const glm::vec3 center(item.transform * glm::vec4(placed.center, 1.0f));
            const float away = glm::length(center - view.position) - placed.radius;
            if (placed.range > 0.0f && away > std::min(placed.range, view_ * 1.2f))
                continue; // au-dela, tout est dans la brume
            if (placed.range > 0.0f && placed.all.size() == 1 && away > 12.0f) {
                readSight(placed.sight);
                if (placed.sight.hidden && placed.sight.seen >= frame_ - 1) {
                    placed.sight.seen = frame_;
                    ++hidden_;
                    continue;
                }
            }
            if (std::all_of(std::begin(planes), std::end(planes), [&](const glm::vec4& plane) {
                    return glm::dot(glm::vec3(plane), center) + plane.w > -placed.radius;
                })) {
                placed.visible.push_back(item);
                placed.sight.seen = frame_;
                placed.distance = std::min(placed.distance, glm::length(center - view.position));
            }
        }
        triangles_ += placed.model.triangles() * static_cast<int>(placed.visible.size());
        if (!placed.visible.empty()) {
            ordered_.push_back(&placed);
            ++drawn_;
        }
    }
    // Du plus proche au plus loin : moins de pixels calcules pour rien.
    std::sort(ordered_.begin(), ordered_.end(), [](const Placed* a, const Placed* b) { return a->distance < b->distance; });

    order_.clear();
    for (const BoxInstance& box : boxes) {
        const glm::vec3 center(box.transform[3]);
        const float size = std::sqrt(glm::dot(glm::vec3(box.transform[0]), glm::vec3(box.transform[0]))
            + glm::dot(glm::vec3(box.transform[1]), glm::vec3(box.transform[1]))
            + glm::dot(glm::vec3(box.transform[2]), glm::vec3(box.transform[2])));
        const bool inside = std::all_of(std::begin(planes), std::end(planes), [&](const glm::vec4& plane) {
            return glm::dot(glm::vec3(plane), center) + plane.w > -size;
        });
        if (!inside)
            continue;
        // Du plus proche au plus loin, la route en dernier : moins de pixels calcules pour rien.
        const bool road = static_cast<int>(box.color.a + 0.5f) == static_cast<int>(Material::Road);
        order_.emplace_back(road ? 1.0e9f : glm::length(center - view.position) - size, &box);
    }
    std::sort(order_.begin(), order_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    visible_.clear();
    for (const auto& item : order_)
        visible_.push_back(*item.second);
}

void SceneRenderer::light(Shader& shader, bool sheltered) const
{
    const Look day;
    shader.set("uSunLight", look_.sun);
    const float dim = 1.0f - 0.45f * look_.night; // a l'abri la nuit : lampes, plus sombre que le jour
    shader.set("uSkyLight", sheltered ? day.sky * dim : look_.sky + look_.flash * glm::vec3(1.2f));
    shader.set("uBounce", sheltered ? day.bounce * dim : look_.bounce);
    // La brume rejoint l'horizon a la distance de vue : la ville lointaine s'y fond au lieu d'apparaitre.
    shader.set("uFog", glm::vec4(look_.fog, std::max(look_.haze, 2.3f / (view_ * view_))));
}

// Gouttes et flocons : tout se calcule sur la puce graphique, dans une boite autour de la camera.
void SceneRenderer::drawDrops(const View& view)
{
    if (look_.sheltered || (look_.rain < 0.02f && look_.flakes < 0.02f))
        return;
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    drops_.use();
    drops_.set("uViewProjection", view.projection * view.view);
    drops_.set("uCamera", view.position);
    drops_.set("uRight", glm::vec3(view.view[0][0], view.view[1][0], view.view[2][0]));
    drops_.set("uTime", time_);
    glBindVertexArray(emptyArray_);
    if (look_.rain >= 0.02f) {
        drops_.set("uFall", glm::vec4(1.6f * look_.wind, -11.0f, 0.9f * look_.wind, 0.0f));
        drops_.set("uDrop", glm::vec2(0.0065f, 0.46f));
        drops_.set("uRound", 0.0f);
        drops_.set("uTint", glm::vec4(look_.middle * 1.3f + 0.14f, 0.42f));
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(2600.0f * look_.rain * (0.55f + 0.45f * quality_.detail)));
    }
    if (look_.flakes >= 0.02f) {
        drops_.set("uFall", glm::vec4(0.7f * look_.wind, -1.25f, 0.4f * look_.wind, 1.0f));
        drops_.set("uDrop", glm::vec2(0.030f, 0.060f));
        drops_.set("uRound", 1.0f);
        drops_.set("uTint", glm::vec4(1.05f, 1.06f, 1.1f, 0.95f));
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(2000.0f * look_.flakes * (0.55f + 0.45f * quality_.detail)));
    }
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void SceneRenderer::draw(const View& view, const std::vector<BoxInstance>& boxes,
    const std::vector<BoxInstance>& characters, const std::vector<CharacterInstance*>& people, const Graphics& graphics,
    int outputWidth, int outputHeight, float scale)
{
    if (!ready_)
        return;
    view_ = graphics.fog ? graphics.view : 100000.0f; // sans brume, on ne coupe rien
    const bool shadows = graphics.shadows && shadowsReady_;
    ++frame_;
    const glm::mat4 rows = glm::transpose(view.projection * view.view);
    const glm::vec4 sides[6] = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1], rows[3] - rows[1], rows[3] + rows[2], rows[3] - rows[2]};
    for (int i = 0; i < 6; ++i)
        planes_[i] = sides[i] / glm::length(glm::vec3(sides[i]));
    findNear(view.position);
    {
        const Profile::Scope timer(Profile::Props);
        gatherProps(view);
        gatherMoving(view);
        sendProps();
    }
    {
        const Profile::Scope timer(Profile::Skin);
        for (CharacterInstance* who : people)
            who->update(view.position, planes_);
    }
    passes_.begin();
    time_ = static_cast<float>(SDL_GetTicks() % 600000u) / 1000.0f;
    if (shadows) {
        const Profile::Scope timer(Profile::Shadows);
        shaders_.clear();
        for (const std::size_t index : near_) {
            const Placed& placed = models_[index];
            if (placed.all.empty() || !placed.model.loaded() || placed.map || placed.radius > 2500.0f || placed.indoor)
                continue;
            const glm::vec3 c(placed.all.front().transform * glm::vec4(placed.center, 1.0f));
            if (placed.all.size() > 1 || glm::length(c - view.position) < placed.radius + 300.0f)
                shaders_.emplace_back(&placed, c);
        }
        shadows_.render(view.position, view.forward, look_.sunDir, boxes, characters, cube_, capsule_, [this](const glm::vec3& center, float radius, int level) {
            for (const auto& item : shaders_) {
                const Placed& placed = *item.first;
                if (level == 2 && placed.range > 0.0f && placed.range < 250.0f)
                    continue; // balcons et corniches : trop fins pour l'ombre lointaine
                if (placed.all.size() > 1 || glm::length(item.second - center) < placed.radius + radius)
                    placed.model.draw(placed.all);
            }
            // Chaque niveau ne dessine que ce qui peut y tomber.
            for (std::size_t i = 0; i < propModels_.size(); ++i)
                propModels_[i].drawShared(spans_[i].casters, spans_[i].casterCount[level]);
        }, [&](const glm::mat4& matrix, int level) {
            if (!peopleReady_)
                return;
            personShadow_.use();
            personShadow_.set("uViewProjection", matrix);
            for (const CharacterInstance* who : people) {
                const float away = glm::length(who->center() - view.position);
                if (away < (level == 0 ? 15.0f : 26.0f))
                    who->draw(personShadow_, CharacterInstance::Pass::Shadow);
            }
        });
    }
    passes_.end(GpuPasses::Shadows);
    {
        const Profile::Scope timer(Profile::Cull);
        cull(view, boxes);
    }

    if (!post_.begin(outputWidth, outputHeight, scale))
        return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const auto prepare = [&](Shader& shader) {
        shader.use();
        shader.set("uViewProjection", view.projection * view.view);
        shader.set("uSunDirection", look_.sunDir);
        shader.set("uNight", look_.night);
        sendLamps(shader);
        shader.set("uCamera", view.position);
        shader.set("uTime", time_);
        shader.set("uEffects", glm::vec3(shadows ? 1.0f : 0.0f, graphics.fog ? 1.0f : 0.0f,
            graphics.reflections ? 1.0f : 0.0f));
        shader.set("uHeavenLow", look_.low);
        shader.set("uHeavenMid", look_.middle);
        shader.set("uHeavenHigh", look_.high);
        shader.set("uWeather", glm::vec3(look_.wet, look_.snow, look_.flash));
        shader.set("uOutdoor", 1.0f);
        light(shader, false);
        shadows_.bind(shader);
        materials_.bind(shader);
    };
    const Uint64 cityStart = SDL_GetPerformanceCounter();
    // D'abord la profondeur des murs proches : chaque pixel n'est alors eclaire qu'une fois.
    if (prepass_) {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        probe_.use();
        probe_.set("uViewProjection", view.projection * view.view);
        for (const Placed* placed : ordered_) {
            if (!placed->map && placed->distance - placed->radius < 90.0f)
                placed->model.draw(placed->visible);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    passes_.end(GpuPasses::Depth);
    prepare(surface_);
    for (const Placed* placed : ordered_) {
        if (placed->map)
            continue;
        if (placed->indoor)
            surface_.set("uOutdoor", 0.0f);
        placed->model.draw(placed->visible);
        if (placed->indoor)
            surface_.set("uOutdoor", 1.0f);
    }
    passes_.end(GpuPasses::City);
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        propModels_[i].drawShared(spans_[i].visible, spans_[i].visibleCount);
        propFarModels_[i].drawShared(spans_[i].far, spans_[i].farCount);
        triangles_ += propModels_[i].triangles() * static_cast<int>(propVisible_[i].size());
        if (!propLeafy_[i] && !propNearVisible_[i].empty()) {
            propNear_[i].drawShared(spans_[i].near, spans_[i].nearCount);
            triangles_ += propNear_[i].triangles() * spans_[i].nearCount;
        }
    }
    if (focus_) // dans une maison : objets tenus et voitures du garage eclaires comme la piece
        surface_.set("uOutdoor", 0.0f);
    surface_.set("uCarLights", 1.0f);
    const int dents = static_cast<int>(dentAt_.size());
    if (dents > 0) {
        surface_.set("uDentAt", dentAt_.data(), dents);
        surface_.set("uDentPush", dentPush_.data(), dents);
    }
    surface_.set("uDents", dents);
    for (const Bunch& bunch : bunches_) {
        if (!bunch.glass && !bunch.fading) {
            bunch.model->drawShared(bunch.first, bunch.count);
            triangles_ += bunch.model->triangles() * bunch.count;
        }
    }
    if (fadeShader_.ready() && std::any_of(bunches_.begin(), bunches_.end(), [](const Bunch& b) { return b.fading && !b.glass; })) {
        prepare(fadeShader_);
        fadeShader_.set("uOutdoor", focus_ ? 0.0f : 1.0f);
        fadeShader_.set("uDents", dents);
        if (dents > 0) {
            fadeShader_.set("uDentAt", dentAt_.data(), dents);
            fadeShader_.set("uDentPush", dentPush_.data(), dents);
        }
        for (const Bunch& bunch : bunches_) {
            if (!bunch.glass && bunch.fading) {
                bunch.model->drawShared(bunch.first, bunch.count);
                triangles_ += bunch.model->triangles() * bunch.count;
            }
        }
        surface_.use();
    }
    surface_.set("uOutdoor", 1.0f);
    surface_.set("uCarLights", 0.0f);
    surface_.set("uDents", 0); // le reste de la ville n'a pas de bosses
    // Les feuilles decoupees a part : elles percent leur image.
    prepare(leafShader_);
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        if (propLeafy_[i] && !propNearVisible_[i].empty()) {
            propNear_[i].drawShared(spans_[i].near, spans_[i].nearCount);
            triangles_ += propNear_[i].triangles() * spans_[i].nearCount;
        }
    }
    passes_.end(GpuPasses::Props);
    // Le sol a part : lui seul se perce au-dessus de l'eau.
    prepare(groundShader_);
    groundShader_.set("uGround", 3);
    for (const Placed* placed : ordered_) {
        if (!placed->map)
            continue;
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, placed->map);
        glActiveTexture(GL_TEXTURE0);
        groundShader_.set("uGroundRect", placed->rect);
        placed->model.draw(placed->visible);
    }
    if (!visible_.empty() || !characters.empty()) {
        prepare(boxShader_);
        cube_.draw(visible_);
        capsule_.draw(characters);
    }
    Profile::add(Profile::City, static_cast<float>(SDL_GetPerformanceCounter() - cityStart) * 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency()));

    passes_.end(GpuPasses::Ground);
    if (peopleReady_ && !people.empty()) {
        person_.use();
        person_.set("uViewProjection", view.projection * view.view);
        person_.set("uSunDirection", look_.sunDir);
        person_.set("uCamera", view.position);
        person_.set("uEffects", glm::vec3(shadows ? 1.0f : 0.0f, graphics.fog ? 1.0f : 0.0f, 0.0f));
        person_.set("uSkin", 4);
        person_.set("uNight", look_.night);
        sendLamps(person_);
        light(person_, look_.sheltered);
        shadows_.bind(person_);
        materials_.bind(person_);
        for (const auto pass : {CharacterInstance::Pass::Solid, CharacterInstance::Pass::Cut}) {
            const Profile::Scope timer(Profile::Crowd);
            for (const CharacterInstance* who : people) {
                who->draw(person_, pass);
                if (pass == CharacterInstance::Pass::Solid && who->visible())
                    triangles_ += who->model()->triangles(who->level());
            }
        }
        glEnable(GL_CULL_FACE);
    }

    passes_.end(GpuPasses::People);
    {
        const Profile::Scope timer(Profile::Sight);
        testHidden(view);
    }
    passes_.end(GpuPasses::Sight);

    // Le ciel en dernier : seulement la ou rien n'est dessine.
    glDisable(GL_CULL_FACE);
    glm::mat4 rotation = view.view;
    rotation[3] = glm::vec4(0, 0, 0, 1);
    sky_.use();
    sky_.set("uInverse", glm::inverse(view.projection * rotation));
    sky_.set("uSunDirection", look_.sunDir);
    sky_.set("uSunLight", look_.sun);
    sky_.set("uHeavenLow", look_.low);
    sky_.set("uHeavenMid", look_.middle);
    sky_.set("uHeavenHigh", look_.high);
    sky_.set("uClouds", glm::vec4(time_ * (0.004f + 0.02f * look_.wind), look_.cover, look_.flash, look_.night));
    glBindVertexArray(emptyArray_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    passes_.end(GpuPasses::Sky);
    if (std::any_of(bunches_.begin(), bunches_.end(), [](const Bunch& b) { return b.glass; })) { // vitres des vehicules
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_CULL_FACE);
        prepare(glassShader_);
        glassShader_.set("uOutdoor", focus_ ? 0.0f : 1.0f);
        glassShader_.set("uDents", dents);
        if (dents > 0) {
            glassShader_.set("uDentAt", dentAt_.data(), dents);
            glassShader_.set("uDentPush", dentPush_.data(), dents);
        }
        for (const Bunch& bunch : bunches_) {
            if (bunch.glass)
                bunch.model->drawShared(bunch.first, bunch.count);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
    }
    dentAt_.clear();
    dentPush_.clear();
    particles_.draw(view.view, view.projection, view.position);
    drawDrops(view);
    if (peopleReady_ && !people.empty()) { // degrades, sourcils et cils, fondus par-dessus la peau
        person_.use();
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.0f, -2.0f);
        for (const CharacterInstance* who : people) {
            if (who->level() < 2)
                who->draw(person_, CharacterInstance::Pass::Blend);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
    }

    passes_.end(GpuPasses::Glass);
    const Profile::Scope timer(Profile::Post);
    post_.finish(graphics);
    passes_.end(GpuPasses::Post);
}

}
