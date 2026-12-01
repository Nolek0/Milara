#include "render/ShadowMap.h"

#include "core/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <string>

namespace milara {

namespace {

struct Cascade {
    float ahead;  // centre devant la camera
    float radius;
};

constexpr Cascade kLayout[ShadowMap::kCascades] = {{7.0f, 10.0f}, {28.0f, 36.0f}, {88.0f, 104.0f}};
constexpr float kDepth = 120.0f; // jusqu'ou chercher ce qui fait de l'ombre

}

bool ShadowMap::init()
{
    if (!shader_.load("shadow.vert", "shadow.frag"))
        return false;

    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT16, kSize, kSize, kCascades, 0,
        GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glGenFramebuffers(kCascades, framebuffers_);
    bool complete = true;
    for (int i = 0; i < kCascades; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers_[i]);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texture_, 0, i);
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
        complete = complete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete)
        log::error("Ombres indisponibles");
    return complete;
}

void ShadowMap::shutdown()
{
    shader_.destroy();
    glDeleteFramebuffers(kCascades, framebuffers_);
    glDeleteTextures(1, &texture_);
    texture_ = 0;
}

void ShadowMap::render(const glm::vec3& camera, const glm::vec3& forward, const glm::vec3& sun,
    const std::vector<BoxInstance>& boxes, const std::vector<BoxInstance>& characters,
    InstancedMesh& cube, InstancedMesh& capsule, const std::function<void(const glm::vec3&, float, int)>& drawModels,
    const std::function<void(const glm::mat4&, int)>& drawPeople)
{
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    glViewport(0, 0, kSize, kSize);
    shader_.use();

    // Le niveau proche a chaque image ; le moyen deux fois sur trois, le lointain une fois sur trois.
    turn_ = (turn_ + 1) % 3;
    for (int i = 0; i < kCascades; ++i) {
        if (drawn_ && ((i == 1 && turn_ == 0) || (i == 2 && turn_ != 0)))
            continue;
        const float radius = kLayout[i].radius;
        const glm::mat4 rotation = glm::lookAt(glm::vec3(0.0f), -sun, glm::vec3(0, 1, 0));
        glm::vec3 center = glm::vec3(rotation * glm::vec4(camera + forward * kLayout[i].ahead, 1.0f));
        // Cale sur la grille de l'ombre : sinon les bords scintillent quand on bouge.
        const float texel = 2.0f * radius / kSize;
        center.x = std::floor(center.x / texel) * texel;
        center.y = std::floor(center.y / texel) * texel;
        const glm::mat4 projection = glm::ortho(center.x - radius, center.x + radius, center.y - radius,
            center.y + radius, -center.z - kDepth, -center.z + radius * 2.0f);
        matrices_[static_cast<std::size_t>(i)] = projection * rotation;
        turned_ = rotation;
        // De la place tournee a la texture : une echelle et un decalage suffisent.
        scales_[static_cast<std::size_t>(i)] = glm::vec3(projection[0][0], projection[1][1], projection[2][2]) * 0.5f;
        offsets_[static_cast<std::size_t>(i)] = glm::vec3(projection[3]) * 0.5f + 0.5f;

        casters_.clear();
        for (const BoxInstance& box : boxes) {
            const float halfHeight = glm::length(glm::vec3(box.transform[1]));
            if (halfHeight < 0.02f || box.color.a > 3.5f)
                continue; // marquages au sol et lumieres
            const float size = std::sqrt(glm::dot(glm::vec3(box.transform[0]), glm::vec3(box.transform[0]))
                + halfHeight * halfHeight + glm::dot(glm::vec3(box.transform[2]), glm::vec3(box.transform[2])));
            const glm::vec3 p = glm::vec3(rotation * box.transform[3]) - center;
            if (std::fabs(p.x) < radius + size && std::fabs(p.y) < radius + size && p.z > -radius * 2.0f - size)
                casters_.push_back(box);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers_[i]);
        glClear(GL_DEPTH_BUFFER_BIT);
        shader_.set("uViewProjection", matrices_[static_cast<std::size_t>(i)]);
        cube.draw(casters_);
        capsule.draw(characters);
        // Ce qui fait de l'ombre ici : autour du niveau, et vers le soleil.
        drawModels(camera + forward * kLayout[i].ahead + sun * (kDepth * 0.35f), radius + kDepth * 0.4f, i);
        if (i < 2)
            drawPeople(matrices_[static_cast<std::size_t>(i)], i);
        shader_.use();
    }
    drawn_ = true;
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowMap::bind(const Shader& shader) const
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);
    shader.set("uShadow", 0);
    static const char* const scales[] = {"uShadowScale[0]", "uShadowScale[1]", "uShadowScale[2]"};
    static const char* const offsets[] = {"uShadowOffset[0]", "uShadowOffset[1]", "uShadowOffset[2]"};
    static_assert(kCascades == 3);
    shader.set("uShadowTurn", turned_);
    for (std::size_t i = 0; i < kCascades; ++i) {
        shader.set(scales[i], scales_[i]);
        shader.set(offsets[i], offsets_[i]);
    }
}

}
