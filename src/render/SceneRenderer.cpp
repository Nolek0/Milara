#include "render/SceneRenderer.h"

namespace milara {

namespace {
const glm::vec3 kSun = glm::normalize(glm::vec3(0.50f, 0.62f, -0.42f)); // fin d'apres-midi
}

bool SceneRenderer::init(float characterRadius, float characterHeight)
{
    ready_ = surface_.load("box.vert", "box.frag") && sky_.load("sky.vert", "sky.frag");
    if (!ready_)
        return false;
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
    glDeleteVertexArrays(1, &emptyArray_);
    emptyArray_ = 0;
    ready_ = false;
}

void SceneRenderer::draw(const View& view, const std::vector<BoxInstance>& boxes,
    const std::vector<BoxInstance>& characters)
{
    if (!ready_)
        return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);

    surface_.use();
    surface_.set("uViewProjection", view.projection * view.view);
    surface_.set("uSunDirection", kSun);
    surface_.set("uCamera", view.position);
    cube_.draw(boxes);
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
}

}
