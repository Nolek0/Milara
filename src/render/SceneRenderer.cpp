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
// Une voiture ou un arbre au loin : quelques facettes, de la meme taille et de la meme couleur.
ModelData silhouette(const ModelData& full, bool car)
{
    ModelData out;
    out.low = full.low;
    out.high = full.high;
    const auto add = [&out](const std::vector<glm::vec3>& ring, unsigned char r, unsigned char g, unsigned char b, unsigned char layer) {
        glm::vec3 n = glm::normalize(glm::cross(ring[1] - ring[0], ring[2] - ring[0]));
        const unsigned first = static_cast<unsigned>(out.vertices.size());
        for (const glm::vec3& p : ring) {
            ModelData::Vertex v = {};
            for (int k = 0; k < 3; ++k) {
                v.position[k] = p[k];
                v.normal[k] = static_cast<signed char>(n[k] * 127.0f);
            }
            v.normal[3] = 115;
            v.color[0] = r;
            v.color[1] = g;
            v.color[2] = b;
            v.color[3] = layer;
            out.vertices.push_back(v);
        }
        for (unsigned k = 2; k < ring.size(); ++k)
            out.indices.insert(out.indices.end(), {first, first + k - 1, first + k});
    };
    // Tronc de pyramide : quatre cotes et un dessus.
    const auto frustum = [&](const glm::vec3& a, const glm::vec3& b, float inX0, float inX1, float inZ, unsigned char r, unsigned char g, unsigned char bl, unsigned char side, unsigned char top) {
        const glm::vec3 l0(a.x, a.y, a.z), l1(b.x, a.y, a.z), l2(b.x, a.y, b.z), l3(a.x, a.y, b.z);
        const glm::vec3 h0(a.x + inX0, b.y, a.z + inZ), h1(b.x - inX1, b.y, a.z + inZ), h2(b.x - inX1, b.y, b.z - inZ), h3(a.x + inX0, b.y, b.z - inZ);
        add({l0, h0, h1, l1}, r, g, bl, side);
        add({l1, h1, h2, l2}, r, g, bl, side);
        add({l2, h2, h3, l3}, r, g, bl, side);
        add({l3, h3, h0, l0}, r, g, bl, side);
        add({h0, h3, h2, h1}, car ? 255 : r, car ? 255 : g, car ? 255 : bl, top);
    };
    const glm::vec3 size = full.high - full.low;
    if (car) {
        const bool tall = size.y > 2.0f;
        const float belt = full.low.y + size.y * (tall ? 0.72f : 0.60f);
        frustum({full.low.x, full.low.y + size.y * 0.16f, full.low.z}, {full.high.x, belt, full.high.z}, 0.06f, 0.10f, 0.05f, 255, 255, 255, 72, 72);
        frustum({full.low.x + size.x * (tall ? 0.03f : 0.14f), belt, full.low.z + 0.10f}, {full.high.x - size.x * (tall ? 0.16f : 0.26f), full.high.y, full.high.z - 0.10f}, size.x * 0.08f, size.x * 0.12f, 0.12f, 30, 33, 38, 73, 72);
        return out;
    }
    // Couleur moyenne du feuillage et forme en boule allongee.
    glm::vec3 color(0.0f);
    float count = 0.0f;
    float bottom = full.high.y;
    for (const ModelData::Vertex& v : full.vertices) {
        if (v.color[1] <= v.color[0])
            continue; // le tronc
        color += glm::vec3(v.color[0], v.color[1], v.color[2]);
        count += 1.0f;
        bottom = std::min(bottom, v.position[1]);
    }
    color = count > 0.0f ? color / count : glm::vec3(70, 110, 45);
    const unsigned char r = static_cast<unsigned char>(color.x), g = static_cast<unsigned char>(color.y), b = static_cast<unsigned char>(color.z);
    if (count <= 0.0f || bottom > full.high.y - 0.3f)
        bottom = full.low.y + size.y * 0.3f;
    const glm::vec3 c((full.low.x + full.high.x) * 0.5f, 0.0f, (full.low.z + full.high.z) * 0.5f);
    const float wide = std::max(size.x, size.z) * 0.46f;
    const float heights[4] = {bottom, bottom + (full.high.y - bottom) * 0.28f, bottom + (full.high.y - bottom) * 0.68f, full.high.y};
    const float radii[4] = {wide * 0.45f, wide, wide * 0.85f, wide * 0.15f};
    constexpr int kSides = 6;
    for (int level = 0; level < 3; ++level) {
        for (int k = 0; k < kSides; ++k) {
            const float a0 = 6.2831853f * (static_cast<float>(k) + 0.5f * static_cast<float>(level)) / kSides;
            const float a1 = a0 + 6.2831853f / kSides;
            const auto at = [&](float angle, int l) { return c + glm::vec3(std::cos(angle) * radii[l], heights[l], std::sin(angle) * radii[l]); };
            add({at(a0, level), at(a0, level + 1), at(a1, level + 1), at(a1, level)}, r, g, b, 69);
        }
    }
    const float thin = std::max(size.y * 0.018f, 0.10f);
    frustum({c.x - thin, full.low.y, c.z - thin}, {c.x + thin, bottom + 0.2f, c.z + thin}, 0.02f, 0.02f, 0.02f, 92, 70, 50, 71, 71);
    return out;
}

constexpr float kNear = 52.0f; // metres : en deca, les objets ont leur version detaillee
const glm::vec3 kSun = glm::normalize(glm::vec3(0.50f, 0.56f, 0.16f)); // fin d'apres-midi
}

bool SceneRenderer::init(float characterRadius, float characterHeight)
{
    ready_ = surface_.load("box.vert", "box.frag")
        && groundShader_.load("box.vert", "box.frag", "#define GROUND\n")
        && leafShader_.load("box.vert", "box.frag", "#define LEAVES\n") && sky_.load("sky.vert", "sky.frag") && post_.init();
    if (!ready_)
        return false;
    shadowsReady_ = shadows_.init();
    if (!probe_.load("shadow.vert", "shadow.frag"))
        log::error("Test d'occlusion indisponible");
    if (!glassShader_.load("box.vert", "box.frag", "#define GLASS\n"))
        log::error("Vitres indisponibles");
    particles_.init();
    glGenBuffers(1, &arenaBuffer_);
    peopleReady_ = person_.load("person.vert", "person.frag") && personShadow_.load("person_shadow.vert", "shadow.frag");
    materials_.init(paths::asset("textures/materials.mta"));
    cube_.init(InstancedMesh::cube());
    capsule_.init(InstancedMesh::capsule(characterRadius, characterHeight));
    glGenVertexArrays(1, &emptyArray_);
    return true;
}

void SceneRenderer::shutdown()
{
    streamer_.reset();
    surface_.destroy();
    groundShader_.destroy();
    leafShader_.destroy();
    glassShader_.destroy();
    particles_.shutdown();
    sky_.destroy();
    person_.destroy();
    probe_.destroy();
    personShadow_.destroy();
    cube_.shutdown();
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
            if (placed.range > 0.0f) {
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
    propRanges_.resize(propModels_.size(), 150.0f);
    for (std::size_t i = 0; i < propRanges_.size(); ++i) {
        // Grace aux silhouettes, voitures et arbres se voient de bien plus loin.
        propRanges_[i] = propFarModels_[i].loaded() ? (propCar_[i] ? 330.0f : 460.0f) : std::min(propRanges_[i] * 1.5f, std::max(propRanges_[i], 260.0f));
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
    for (const std::size_t cellIndex : nearCells_) {
        PropCell& propCell = propCells_[cellIndex];
        const glm::vec2 to = propCell.center - eye;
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
            const float d = glm::length(glm::vec2(p.x, p.z) - eye);
            const float range = propRanges_[static_cast<std::size_t>(item.first)] * quality_.distance;
            if (ahead && d < range && glm::dot(glm::vec2(p.x, p.z) - eye, forward) > -6.0f) {
                const std::size_t m = static_cast<std::size_t>(item.first);
                std::vector<BoxInstance>& list = d < (propCar_[m] ? near * 0.80f : near) && propNear_[m].loaded() ? propNearVisible_[m] : d > (propCar_[m] ? 88.0f : 120.0f) && propFarModels_[m].loaded() ? propFarVisible_[m] : propVisible_[m];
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
}

// Les voitures qui roulent rejoignent les objets de la ville.
void SceneRenderer::gatherMoving(const View& view)
{
    for (const Moving& item : moving_) {
        const std::size_t m = static_cast<std::size_t>(item.model);
        if (item.model < 0 || m >= propModels_.size())
            continue;
        if (item.drawn)
            propVisible_[m].push_back(item.place);
        const float away = glm::length(glm::vec3(item.place.transform[3]) - view.position);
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

bool SceneRenderer::parkedHidden(std::size_t i) const
{
    return propCells_[parked_[i].first].items[parked_[i].second].second.color.a < 0.0f;
}

void SceneRenderer::hero(const StaticModel& model, const glm::mat4& place, const glm::vec3& color, bool glass)
{
    if (model.loaded())
        heroes_.push_back({&model, {place, glm::vec4(color, static_cast<float>(Material::Textured))}, glass, 0});
}

void SceneRenderer::far(int model, const glm::mat4& place, const glm::vec3& color, bool drawn, bool shadow)
{
    moving_.push_back({model, {place, glm::vec4(color, static_cast<float>(Material::Textured))}, drawn, shadow});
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
    std::stable_sort(heroes_.begin(), heroes_.end(), [](const Hero& a, const Hero& b) { return a.glass != b.glass ? b.glass : a.model < b.model; });
    bunches_.clear();
    for (const Hero& hero : heroes_) {
        if (bunches_.empty() || bunches_.back().model != hero.model || bunches_.back().glass != hero.glass)
            bunches_.push_back({hero.model, static_cast<int>(arena_.size()), 0, hero.glass});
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
    const glm::mat4 box = glm::scale(glm::translate(glm::mat4(1.0f), center), half);
    glBeginQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, sight.query);
    cube_.draw({{box, glm::vec4(1.0f)}});
    glEndQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE);
    sight.pending = true;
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
    for (Placed& placed : models_) {
        if (placed.range <= 0.0f || placed.sight.seen != frame_ || !placed.model.loaded() || placed.all.size() != 1)
            continue;
        const glm::vec3 half = (placed.high - placed.low) * 0.5f + glm::vec3(2.0f);
        const glm::vec3 to = glm::abs(view.position - placed.center) - half;
        if (std::max({to.x, to.y, to.z}) < 10.0f) { // la camera est dedans ou tout pres
            placed.sight.hidden = false;
            continue;
        }
        // Un morceau cache est reteste une image sur deux, un morceau visible une sur huit.
        if ((frame_ + static_cast<int>(&placed - models_.data())) % (placed.sight.hidden ? 2 : 8) != 0)
            continue;
        if (++tests > 60)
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
        if ((frame_ + static_cast<int>(&cell - propCells_.data())) % (cell.sight.hidden ? 3 : 8) != 0)
            continue;
        if (++tests > 60)
            break;
        testSight(cell.sight, center, half);
    }
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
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
    for (Placed& placed : models_) {
        placed.visible.clear();
        placed.distance = 1.0e9f;
        for (const BoxInstance& item : placed.all) {
            if (!placed.model.loaded())
                break;
            const glm::vec3 center(item.transform * glm::vec4(placed.center, 1.0f));
            const float away = glm::length(center - view.position) - placed.radius;
            if (placed.range > 0.0f && away > placed.range)
                continue;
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

void SceneRenderer::draw(const View& view, const std::vector<BoxInstance>& boxes,
    const std::vector<BoxInstance>& characters, const std::vector<CharacterInstance*>& people, const Graphics& graphics,
    int outputWidth, int outputHeight, float scale)
{
    if (!ready_)
        return;
    const bool shadows = graphics.shadows && shadowsReady_;
    ++frame_;
    const glm::mat4 rows = glm::transpose(view.projection * view.view);
    const glm::vec4 sides[6] = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1], rows[3] - rows[1], rows[3] + rows[2], rows[3] - rows[2]};
    for (int i = 0; i < 6; ++i)
        planes_[i] = sides[i] / glm::length(glm::vec3(sides[i]));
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
    time_ = static_cast<float>(SDL_GetTicks() % 600000u) / 1000.0f;
    if (shadows) {
        const Profile::Scope timer(Profile::Shadows);
        shaders_.clear();
        for (const Placed& placed : models_) {
            if (placed.all.empty() || !placed.model.loaded() || placed.map || placed.radius > 2500.0f)
                continue;
            const glm::vec3 c(placed.all.front().transform * glm::vec4(placed.center, 1.0f));
            if (placed.all.size() > 1 || glm::length(c - view.position) < placed.radius + 300.0f)
                shaders_.emplace_back(&placed, c);
        }
        shadows_.render(view.position, view.forward, kSun, boxes, characters, cube_, capsule_, [this](const glm::vec3& center, float radius, int level) {
            for (const auto& item : shaders_) {
                const Placed& placed = *item.first;
                if (level == 2 && placed.range > 0.0f && placed.range < 200.0f)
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
        shader.set("uSunDirection", kSun);
        shader.set("uCamera", view.position);
        shader.set("uTime", time_);
        shader.set("uEffects", glm::vec3(shadows ? 1.0f : 0.0f, graphics.fog ? 1.0f : 0.0f,
            graphics.reflections ? 1.0f : 0.0f));
        shadows_.bind(shader);
        materials_.bind(shader);
    };
    const Uint64 cityStart = SDL_GetPerformanceCounter();
    prepare(surface_);
    for (const Placed* placed : ordered_) {
        if (!placed->map)
            placed->model.draw(placed->visible);
    }
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        propModels_[i].drawShared(spans_[i].visible, spans_[i].visibleCount);
        propFarModels_[i].drawShared(spans_[i].far, spans_[i].farCount);
        triangles_ += propModels_[i].triangles() * static_cast<int>(propVisible_[i].size());
        if (!propLeafy_[i] && !propNearVisible_[i].empty()) {
            propNear_[i].drawShared(spans_[i].near, spans_[i].nearCount);
            triangles_ += propNear_[i].triangles() * spans_[i].nearCount;
        }
    }
    for (const Bunch& bunch : bunches_) {
        if (!bunch.glass) {
            bunch.model->drawShared(bunch.first, bunch.count);
            triangles_ += bunch.model->triangles() * bunch.count;
        }
    }
    // Les feuilles decoupees a part : elles percent leur image.
    prepare(leafShader_);
    for (std::size_t i = 0; i < propModels_.size(); ++i) {
        if (propLeafy_[i] && !propNearVisible_[i].empty()) {
            propNear_[i].drawShared(spans_[i].near, spans_[i].nearCount);
            triangles_ += propNear_[i].triangles() * spans_[i].nearCount;
        }
    }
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
    surface_.use();
    cube_.draw(visible_);
    capsule_.draw(characters);
    Profile::add(Profile::City, static_cast<float>(SDL_GetPerformanceCounter() - cityStart) * 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency()));

    if (peopleReady_ && !people.empty()) {
        person_.use();
        person_.set("uViewProjection", view.projection * view.view);
        person_.set("uSunDirection", kSun);
        person_.set("uCamera", view.position);
        person_.set("uEffects", glm::vec3(shadows ? 1.0f : 0.0f, graphics.fog ? 1.0f : 0.0f, 0.0f));
        person_.set("uSkin", 4);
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

    {
        const Profile::Scope timer(Profile::Sight);
        testHidden(view);
    }

    // Le ciel en dernier : seulement la ou rien n'est dessine.
    glDisable(GL_CULL_FACE);
    glm::mat4 rotation = view.view;
    rotation[3] = glm::vec4(0, 0, 0, 1);
    sky_.use();
    sky_.set("uInverse", glm::inverse(view.projection * rotation));
    sky_.set("uSunDirection", kSun);
    glBindVertexArray(emptyArray_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    if (std::any_of(bunches_.begin(), bunches_.end(), [](const Bunch& b) { return b.glass; })) { // vitres des vehicules
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_CULL_FACE);
        prepare(glassShader_);
        for (const Bunch& bunch : bunches_) {
            if (bunch.glass)
                bunch.model->drawShared(bunch.first, bunch.count);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
    }
    particles_.draw(view.view, view.projection, view.position);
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

    const Profile::Scope timer(Profile::Post);
    post_.finish(graphics);
}

}
