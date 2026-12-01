#include "render/Particles.h"

#include "core/Log.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace milara {

namespace {
const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}
}

bool Particles::init()
{
    ready_ = shader_.load("smoke.vert", "smoke.frag") && marks_.load("mark.vert", "mark.frag");
    if (!ready_) {
        log::error("Fumee indisponible");
        return false;
    }
    glGenVertexArrays(1, &array_);
    glGenBuffers(1, &buffer_);
    glBindVertexArray(array_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    for (GLuint i = 0; i < 3; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), offset(i * sizeof(glm::vec4)));
        glVertexAttribDivisor(i, 1);
    }
    glGenVertexArrays(1, &markArray_);
    glGenBuffers(1, &markBuffer_);
    glBindVertexArray(markArray_);
    glBindBuffer(GL_ARRAY_BUFFER, markBuffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), nullptr);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    puffs_.reserve(kMost);
    return true;
}

void Particles::shutdown()
{
    shader_.destroy();
    marks_.destroy();
    glDeleteVertexArrays(1, &array_);
    glDeleteVertexArrays(1, &markArray_);
    glDeleteBuffers(1, &buffer_);
    glDeleteBuffers(1, &markBuffer_);
    array_ = buffer_ = markArray_ = markBuffer_ = 0;
    ready_ = false;
}

void Particles::clear()
{
    puffs_.clear();
    strips_.clear();
    nextMark_ = 0;
}

void Particles::add(const Puff& puff)
{
    if (puffs_.size() < kMost)
        puffs_.push_back(puff);
}

void Particles::mark(const glm::vec3& from, const glm::vec3& to, float width, float strength)
{
    glm::vec3 along = to - from;
    along.y = 0.0f;
    const float length = glm::length(along);
    if (length < 0.02f || length > 4.0f)
        return;
    along /= length;
    const glm::vec3 side = glm::vec3(-along.z, 0.0f, along.x) * width * 0.5f;
    Mark mark;
    mark.corner[0] = from - side;
    mark.corner[1] = from + side;
    mark.corner[2] = to + side;
    mark.corner[3] = to - side;
    mark.strength = strength;
    if (strips_.size() < kMarks) {
        strips_.push_back(mark);
    } else {
        strips_[nextMark_] = mark;
        nextMark_ = (nextMark_ + 1) % kMarks;
    }
}

void Particles::update(float seconds)
{
    for (Puff& p : puffs_) {
        p.age += seconds;
        p.place += p.speed * seconds;
        p.speed *= std::exp(-1.6f * seconds);
        p.speed.y += 0.35f * seconds; // l'air chaud monte
        p.size += p.grow * seconds;
        p.grow *= std::exp(-0.7f * seconds);
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [](const Puff& p) { return p.age >= p.life; }), puffs_.end());
    for (Mark& m : strips_)
        m.age += seconds;
}

void Particles::draw(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& camera)
{
    if (!ready_)
        return;
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    if (!strips_.empty()) {
        corners_.clear();
        for (const Mark& m : strips_) {
            const float strength = m.strength * std::clamp(1.0f - (m.age - 25.0f) / 15.0f, 0.0f, 1.0f);
            if (strength <= 0.01f || glm::length(m.corner[0] - camera) > 90.0f)
                continue;
            for (const int k : {0, 1, 2, 0, 2, 3})
                corners_.emplace_back(m.corner[k] + glm::vec3(0, 0.022f, 0), strength);
        }
        if (!corners_.empty()) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-2.0f, -4.0f);
            marks_.use();
            marks_.set("uViewProjection", projection * view);
            glBindVertexArray(markArray_);
            glBindBuffer(GL_ARRAY_BUFFER, markBuffer_);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(corners_.size() * sizeof(glm::vec4)), corners_.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(corners_.size()));
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
    }
    if (!puffs_.empty()) {
        std::sort(puffs_.begin(), puffs_.end(), [&](const Puff& a, const Puff& b) {
            const glm::vec3 x = a.place - camera;
            const glm::vec3 y = b.place - camera;
            return glm::dot(x, x) > glm::dot(y, y);
        });
        sent_.clear();
        for (const Puff& p : puffs_) {
            const float t = p.age / p.life;
            const float fade = std::min(t * 8.0f, 1.0f) * (1.0f - t) * (1.0f - t * 0.4f);
            sent_.push_back({glm::vec4(p.place, p.size), glm::vec4(p.color, p.alpha * fade), glm::vec4(p.turn + p.age * 0.5f, t, 0, 0)});
        }
        shader_.use();
        shader_.set("uView", view);
        shader_.set("uProjection", projection);
        glBindVertexArray(array_);
        glBindBuffer(GL_ARRAY_BUFFER, buffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sent_.size() * sizeof(Vertex)), sent_.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(sent_.size()));
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

}
