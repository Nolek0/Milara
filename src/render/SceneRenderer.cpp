#include "render/SceneRenderer.h"

#include "platform/Paths.h"

#include <algorithm>
#include <cmath>

namespace milara {

namespace {
const glm::vec3 kSun = glm::normalize(glm::vec3(-0.34f, 0.62f, 0.46f)); // fin d'apres-midi
}

bool SceneRenderer::init(float characterRadius, float characterHeight)
{
    ready_ = surface_.load("box.vert", "box.frag") && sky_.load("sky.vert", "sky.frag") && post_.init();
    if (!ready_)
        return false;
    shadowsReady_ = shadows_.init();
    cube_.init(InstancedMesh::cube());
    capsule_.init(InstancedMesh::capsule(characterRadius, characterHeight));
    glGenVertexArrays(1, &emptyArray_);
    return true;
}

void SceneRenderer::shutdown()
{
    surface_.destroy();
    sky_.destroy();
    cube_.shutdown();
    capsule_.shutdown();
    for (Placed& placed : models_)
        placed.model.shutdown();
    models_.clear();
    shadows_.shutdown();
    post_.shutdown();
    glDeleteVertexArrays(1, &emptyArray_);
    emptyArray_ = 0;
    ready_ = false;
}

bool SceneRenderer::addModel(const std::string& file, const glm::mat4& transform)
{
    auto found = std::find_if(models_.begin(), models_.end(), [&](const Placed& p) { return p.file == file; });
    if (found == models_.end()) {
        ModelData data;
        Placed placed;
        placed.file = file;
        if (!data.load(paths::asset("models/" + file)))
            return false;
        if (!placed.model.init(data)) {
            placed.model.shutdown();
            return false;
        }
        models_.push_back(std::move(placed));
        found = models_.end() - 1;
    }
    found->all.push_back({transform, {1.0f, 1.0f, 1.0f, static_cast<float>(Material::Textured)}});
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
    for (Placed& placed : models_) {
        placed.visible.clear();
        for (const BoxInstance& item : placed.all) {
            const glm::vec3 center(item.transform * glm::vec4(placed.model.center(), 1.0f));
            if (std::all_of(std::begin(planes), std::end(planes), [&](const glm::vec4& plane) {
                    return glm::dot(glm::vec3(plane), center) + plane.w > -placed.model.radius();
                }))
                placed.visible.push_back(item);
        }
        triangles_ += placed.model.triangles() * static_cast<int>(placed.visible.size());
    }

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
        shadows_.render(view.position, view.forward, kSun, boxes, characters, cube_, capsule_, [this] {
            for (const Placed& placed : models_)
                placed.model.draw(placed.all, false);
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
    surface_.set("uAlbedo", 1);
    for (const Placed& placed : models_)
        placed.model.draw(placed.visible, true);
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
