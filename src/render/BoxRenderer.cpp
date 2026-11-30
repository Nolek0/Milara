#include "render/BoxRenderer.h"

#include <cstddef>

namespace milara {

namespace {

constexpr int kVertexCount = 36;

// Cube de -1 a 1 : position puis normale, faces dans le sens direct.
std::vector<float> cube()
{
    std::vector<float> data;
    for (int axis = 0; axis < 3; ++axis) {
        for (int side = -1; side <= 1; side += 2) {
            glm::vec3 n(0.0f);
            n[axis] = static_cast<float>(side);
            glm::vec3 u(0.0f);
            u[(axis + 1) % 3] = 1.0f;
            const glm::vec3 v = glm::cross(n, u);
            const glm::vec3 corners[4] = {n - u - v, n + u - v, n + u + v, n - u + v};
            for (const int i : {0, 1, 2, 0, 2, 3}) {
                data.insert(data.end(), {corners[i].x, corners[i].y, corners[i].z, n.x, n.y, n.z});
            }
        }
    }
    return data;
}

const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

}

bool BoxRenderer::init()
{
    if (!shader_.load("box.vert", "box.frag"))
        return false;

    const std::vector<float> data = cube();
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertices_);
    glGenBuffers(1, &instances_);
    glBindVertexArray(vertexArray_);

    glBindBuffer(GL_ARRAY_BUFFER, vertices_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
    constexpr GLsizei vertexSize = 6 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertexSize, offset(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, vertexSize, offset(3 * sizeof(float)));

    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(2 + i);
        glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, sizeof(BoxInstance), offset(i * sizeof(glm::vec4)));
        glVertexAttribDivisor(2 + i, 1);
    }
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(BoxInstance), offset(offsetof(BoxInstance, color)));
    glVertexAttribDivisor(6, 1);
    glBindVertexArray(0);
    return true;
}

void BoxRenderer::shutdown()
{
    glDeleteVertexArrays(1, &vertexArray_);
    glDeleteBuffers(1, &vertices_);
    glDeleteBuffers(1, &instances_);
    vertexArray_ = vertices_ = instances_ = 0;
    shader_.destroy();
}

void BoxRenderer::draw(const std::vector<BoxInstance>& boxes, const glm::mat4& viewProjection,
    const glm::vec3& camera, const glm::vec3& sky)
{
    if (boxes.empty() || !vertexArray_)
        return;
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(boxes.size() * sizeof(BoxInstance)),
        boxes.data(), GL_STREAM_DRAW);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    shader_.use();
    shader_.set("uViewProjection", viewProjection);
    shader_.set("uSunDirection", glm::normalize(glm::vec3(0.45f, 0.8f, 0.35f)));
    shader_.set("uCamera", camera);
    shader_.set("uSky", sky);
    glBindVertexArray(vertexArray_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, kVertexCount, static_cast<GLsizei>(boxes.size()));
    glBindVertexArray(0);
}

}
