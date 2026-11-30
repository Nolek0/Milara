#include "render/SceneRenderer.h"

#include "core/Log.h"
#include "platform/Paths.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {
const glm::vec3 kSun = glm::normalize(glm::vec3(0.50f, 0.56f, 0.16f)); // fin d'apres-midi
}

bool SceneRenderer::init(float characterRadius, float characterHeight)
{
    ready_ = surface_.load("box.vert", "box.frag") && sky_.load("sky.vert", "sky.frag") && post_.init();
    if (!ready_)
        return false;
    shadowsReady_ = shadows_.init();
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
    sky_.destroy();
    cube_.shutdown();
    capsule_.shutdown();
    for (Placed& placed : models_)
        placed.model.shutdown();
    models_.clear();
    materials_.shutdown();
    glDeleteTextures(1, &ground_);
    ground_ = 0;
    shadows_.shutdown();
    post_.shutdown();
    glDeleteVertexArrays(1, &emptyArray_);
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
        }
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
                    placed.model.shutdown();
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
            streamer_->request(item.second, paths::asset("models/" + models_[item.second].file));
            ++waiting;
        }
        if (!wait || missing == 0 || SDL_GetTicks() - start > 20000)
            return;
        SDL_Delay(2);
    }
}

bool SceneRenderer::setGround(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[2] = {}; // version, taille
    float half = 0.0f;
    if (!stream.read(magic, 4) || !stream.read(reinterpret_cast<char*>(head), sizeof(head))
        || !stream.read(reinterpret_cast<char*>(&half), sizeof(half)) || std::memcmp(magic, "MILG", 4) != 0
        || head[0] != 1 || head[1] == 0 || head[1] > 4096u) {
        log::error("Carte du sol illisible : %s", path.c_str());
        return false;
    }
    std::vector<char> bytes(static_cast<std::size_t>(head[1]) * head[1] * 4);
    if (!stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        return false;
    const GLsizei size = static_cast<GLsizei>(head[1]);
    glGenTextures(1, &ground_);
    glBindTexture(GL_TEXTURE_2D, ground_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    groundHalf_ = half;
    return true;
}

void SceneRenderer::cull(const View& view, const std::vector<BoxInstance>& boxes)
{
    // Les 6 plans de ce que voit la camera.
    const glm::mat4 m = glm::transpose(view.projection * view.view);
    glm::vec4 planes[6] = {m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[3] + m[2], m[3] - m[2]};
    for (glm::vec4& plane : planes)
        plane /= glm::length(glm::vec3(plane));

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
            if (std::all_of(std::begin(planes), std::end(planes), [&](const glm::vec4& plane) {
                    return glm::dot(glm::vec3(plane), center) + plane.w > -placed.radius;
                })) {
                placed.visible.push_back(item);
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
    const std::vector<BoxInstance>& characters, const Graphics& graphics,
    int outputWidth, int outputHeight, float scale)
{
    if (!ready_)
        return;
    const bool shadows = graphics.shadows && shadowsReady_;
    if (shadows)
        shadows_.render(view.position, view.forward, kSun, boxes, characters, cube_, capsule_, [this](const glm::vec3& center, float radius) {
            for (const Placed& placed : models_) {
                if (placed.all.empty() || !placed.model.loaded())
                    continue;
                const glm::vec3 c(placed.all.front().transform * glm::vec4(placed.center, 1.0f));
                if (placed.all.size() > 1 || glm::length(c - center) < placed.radius + radius)
                    placed.model.draw(placed.all);
            }
        });
    cull(view, boxes);

    if (!post_.begin(outputWidth, outputHeight, scale))
        return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    surface_.use();
    surface_.set("uViewProjection", view.projection * view.view);
    surface_.set("uSunDirection", kSun);
    surface_.set("uCamera", view.position);
    surface_.set("uEffects", glm::vec3(shadows ? 1.0f : 0.0f, graphics.fog ? 1.0f : 0.0f,
        graphics.reflections ? 1.0f : 0.0f));
    shadows_.bind(surface_);
    materials_.bind(surface_);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, ground_);
    glActiveTexture(GL_TEXTURE0);
    surface_.set("uGround", 3);
    surface_.set("uGroundHalf", groundHalf_);
    for (const Placed* placed : ordered_)
        placed->model.draw(placed->visible);
    cube_.draw(visible_);
    capsule_.draw(characters);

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

    post_.finish(graphics);
}

}
