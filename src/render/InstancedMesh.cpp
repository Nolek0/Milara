#include "render/InstancedMesh.h"

#include <cmath>
#include <cstddef>

namespace milara {

namespace {

const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

void push(std::vector<float>& data, const glm::vec3& p, const glm::vec3& n)
{
    data.insert(data.end(), {p.x, p.y, p.z, n.x, n.y, n.z});
}

}

std::vector<float> InstancedMesh::cube()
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
            for (const int i : {0, 1, 2, 0, 2, 3})
                push(data, corners[i], n);
        }
    }
    return data;
}

std::vector<float> InstancedMesh::capsule(float radius, float height)
{
    constexpr int slices = 24;
    constexpr int rings = 8; // par demi-sphere
    constexpr float pi = 3.14159265f;

    // Profil du bas vers le haut : normale (horizontale, verticale) et hauteur du centre.
    struct Ring { float out; float up; float center; };
    std::vector<Ring> profile;
    for (int i = 0; i <= rings; ++i) {
        const float a = -pi / 2 + pi / 2 * static_cast<float>(i) / rings;
        profile.push_back({std::cos(a), std::sin(a), radius});
    }
    for (int i = 0; i <= rings; ++i) {
        const float a = pi / 2 * static_cast<float>(i) / rings;
        profile.push_back({std::cos(a), std::sin(a), height - radius});
    }

    std::vector<float> data;
    for (std::size_t r = 0; r + 1 < profile.size(); ++r) {
        for (int s = 0; s < slices; ++s) {
            const auto vertex = [&](std::size_t ring, int slice) {
                const float a = 2 * pi * static_cast<float>(slice) / slices;
                const Ring& p = profile[ring];
                const glm::vec3 n(p.out * std::sin(a), p.up, p.out * std::cos(a));
                push(data, n * radius + glm::vec3(0, p.center, 0), n);
            };
            vertex(r, s); vertex(r, s + 1); vertex(r + 1, s + 1);
            vertex(r, s); vertex(r + 1, s + 1); vertex(r + 1, s);
        }
    }
    return data;
}

void InstancedMesh::init(const std::vector<float>& vertices)
{
    count_ = static_cast<GLsizei>(vertices.size() / 6);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertices_);
    glGenBuffers(1, &instances_);
    glBindVertexArray(vertexArray_);

    glBindBuffer(GL_ARRAY_BUFFER, vertices_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
        vertices.data(), GL_STATIC_DRAW);
    constexpr GLsizei vertexSize = 6 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertexSize, offset(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, vertexSize, offset(3 * sizeof(float)));

    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    for (GLuint i = 0; i < 5; ++i) { // 4 colonnes de la matrice, puis la couleur
        glEnableVertexAttribArray(2 + i);
        glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, sizeof(BoxInstance), offset(i * sizeof(glm::vec4)));
        glVertexAttribDivisor(2 + i, 1);
    }
    static_assert(offsetof(BoxInstance, color) == 4 * sizeof(glm::vec4));
    glBindVertexArray(0);
}

void InstancedMesh::shutdown()
{
    glDeleteVertexArrays(1, &vertexArray_);
    glDeleteBuffers(1, &vertices_);
    glDeleteBuffers(1, &instances_);
    vertexArray_ = vertices_ = instances_ = 0;
}

void InstancedMesh::load(const std::vector<BoxInstance>& instances)
{
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(BoxInstance)), instances.data(), GL_STREAM_DRAW);
    glBindVertexArray(vertexArray_);
}

void InstancedMesh::drawOne(int index) const
{
    glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, count_, 1, static_cast<GLuint>(index));
}

void InstancedMesh::draw(const std::vector<BoxInstance>& instances)
{
    if (instances.empty() || !vertexArray_)
        return;
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(BoxInstance)),
        instances.data(), GL_STREAM_DRAW);
    glBindVertexArray(vertexArray_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, count_, static_cast<GLsizei>(instances.size()));
    glBindVertexArray(0);
}

}
