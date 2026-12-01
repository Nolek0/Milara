#include "render/Character.h"

#include "core/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

constexpr GLenum kBc3Srgb = 0x8C4F; // GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT
constexpr std::size_t kMostBones = 80;
constexpr float kLevels[2] = {7.0f, 20.0f}; // metres : de pres, mi-distance, puis de loin
constexpr float kFar = 140.0f;

struct Vertex {
    float position[3];
    signed char normal[4];
    float uv[2];
    unsigned char joints[4];
    unsigned char weights[4];
};
static_assert(sizeof(Vertex) == 32);

const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

template <typename T>
bool read(std::ifstream& stream, T& out)
{
    return static_cast<bool>(stream.read(reinterpret_cast<char*>(&out), sizeof(T)));
}

template <typename T>
bool readAll(std::ifstream& stream, std::vector<T>& out, std::size_t count)
{
    out.resize(count);
    return count == 0 || static_cast<bool>(stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count * sizeof(T))));
}

bool readName(std::ifstream& stream, std::string& out)
{
    char text[33] = {};
    if (!stream.read(text, 32))
        return false;
    out = text;
    return true;
}

}

bool ClipSet::load(const std::string& path)
{
    bones_.clear();
    clips_.clear();
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[3] = {}; // version, os, animations
    if (!stream || !stream.read(magic, 4) || !read(stream, head) || std::memcmp(magic, "MILA", 4) != 0 || head[0] != 1
        || head[1] == 0 || head[1] > kMostBones || head[2] > 1000u)
        return false;
    bones_.resize(head[1]);
    for (std::string& name : bones_) {
        if (!readName(stream, name))
            return false;
    }
    for (std::uint32_t c = 0; c < head[2]; ++c) {
        Clip clip;
        std::uint32_t frames = 0;
        std::uint32_t loop = 0;
        if (!readName(stream, clip.name) || !read(stream, frames) || !read(stream, loop) || !read(stream, clip.fps)
            || !read(stream, clip.speed) || frames == 0 || frames > 100000u)
            return false;
        clip.loop = loop != 0;
        clip.frames = static_cast<int>(frames);
        std::vector<std::int16_t> packed;
        if (!readAll(stream, clip.hips, frames) || !readAll(stream, packed, static_cast<std::size_t>(frames) * head[1] * 4))
            return false;
        clip.turns.resize(static_cast<std::size_t>(frames) * head[1]);
        for (std::size_t i = 0; i < clip.turns.size(); ++i) {
            const std::int16_t* q = &packed[i * 4]; // x, y, z, w
            clip.turns[i] = glm::normalize(glm::quat(static_cast<float>(q[3]), static_cast<float>(q[0]),
                static_cast<float>(q[1]), static_cast<float>(q[2])));
        }
        clips_.push_back(std::move(clip));
    }
    return true;
}

const ClipSet::Clip* ClipSet::find(const std::string& name) const
{
    const auto found = std::find_if(clips_.begin(), clips_.end(), [&](const Clip& clip) { return clip.name == name; });
    return found == clips_.end() ? nullptr : &*found;
}

bool CharacterModel::load(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[5] = {}; // version, os, textures, niveaux, formes
    if (!stream || !stream.read(magic, 4) || !read(stream, head) || std::memcmp(magic, "MILC", 4) != 0 || head[0] != 1
        || head[1] == 0 || head[1] > kMostBones || head[2] > 64u || head[3] == 0 || head[3] > 4u || head[4] > 64u) {
        log::error("Personnage illisible : %s", path.c_str());
        return false;
    }
    const auto broken = [&] {
        log::error("Personnage abime : %s", path.c_str());
        shutdown();
        return false;
    };
    bones_.resize(head[1]);
    for (std::size_t i = 0; i < bones_.size(); ++i) {
        Bone& bone = bones_[i];
        std::int32_t parent = -1;
        if (!readName(stream, bone.name) || !read(stream, parent) || !read(stream, bone.head) || !read(stream, bone.tail)
            || parent >= static_cast<std::int32_t>(i))
            return broken();
        bone.parent = parent;
        if (bone.name == "pelvis")
            hipHeight_ = std::max(bone.head.y, 0.1f);
    }
    while (glGetError() != GL_NO_ERROR) {}
    for (std::uint32_t t = 0; t < head[2]; ++t) {
        std::uint32_t size[3] = {}; // largeur, hauteur, niveaux
        if (!read(stream, size) || size[0] > 4096u || size[1] > 4096u || size[2] == 0 || size[2] > 13u)
            return broken();
        GLuint texture = 0;
        glGenTextures(1, &texture);
        textures_.push_back(texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        std::vector<char> bytes;
        for (std::uint32_t m = 0; m < size[2]; ++m) {
            std::uint32_t length = 0;
            if (!read(stream, length) || length > 64u * 1024u * 1024u || !readAll(stream, bytes, length))
                return broken();
            glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(m), kBc3Srgb, static_cast<GLsizei>(std::max(size[0] >> m, 1u)),
                static_cast<GLsizei>(std::max(size[1] >> m, 1u)), 0, static_cast<GLsizei>(length), bytes.data());
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(size[2]) - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    if (glGetError() != GL_NO_ERROR)
        log::error("Textures refusees : %s", path.c_str());
    morphs_.resize(head[4]);
    for (std::string& name : morphs_) {
        if (!readName(stream, name))
            return broken();
    }
    for (std::uint32_t l = 0; l < head[3]; ++l) {
        std::uint32_t count[3] = {}; // points, indices, pieces
        if (!read(stream, count) || count[0] > 1000000u || count[1] > 3000000u || count[2] > 64u)
            return broken();
        Lod lod;
        lod.vertexCount = static_cast<int>(count[0]);
        lod.indexCount = static_cast<int>(count[1]);
        for (std::uint32_t p = 0; p < count[2]; ++p) {
            std::uint32_t values[4] = {}; // debut, nombre, texture, drapeaux
            Part part;
            if (!read(stream, values) || !read(stream, part.rough) || values[2] >= head[2]
                || static_cast<std::uint64_t>(values[0]) + values[1] > count[1])
                return broken();
            part.start = static_cast<GLsizei>(values[0]);
            part.count = static_cast<GLsizei>(values[1]);
            part.texture = values[2];
            part.flags = values[3];
            lod.parts.push_back(part);
        }
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        if (!readAll(stream, vertices, count[0]) || !readAll(stream, indices, count[1])
            || !std::all_of(indices.begin(), indices.end(), [&](std::uint32_t i) { return i < count[0]; }))
            return broken();
        lod.morphs.resize(head[4]);
        for (std::vector<Delta>& morph : lod.morphs) {
            std::uint32_t moved = 0;
            if (!read(stream, moved) || moved > count[0] || !readAll(stream, morph, moved)
                || !std::all_of(morph.begin(), morph.end(), [&](const Delta& d) { return d.vertex < count[0]; }))
                return broken();
        }
        glGenVertexArrays(1, &lod.vertexArray);
        glGenBuffers(1, &lod.vertices);
        glGenBuffers(1, &lod.indices);
        glBindVertexArray(lod.vertexArray);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lod.indices);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)), indices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, lod.vertices);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);
        constexpr GLsizei stride = sizeof(Vertex);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(Vertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, stride, offset(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(7);
        glVertexAttribPointer(7, 2, GL_FLOAT, GL_FALSE, stride, offset(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(8);
        glVertexAttribIPointer(8, 4, GL_UNSIGNED_BYTE, stride, offset(offsetof(Vertex, joints)));
        glEnableVertexAttribArray(9);
        glVertexAttribPointer(9, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, offset(offsetof(Vertex, weights)));
        glBindVertexArray(0);
        lods_.push_back(std::move(lod));
    }
    return true;
}

void CharacterModel::shutdown()
{
    for (Lod& lod : lods_) {
        glDeleteVertexArrays(1, &lod.vertexArray);
        glDeleteBuffers(1, &lod.vertices);
        glDeleteBuffers(1, &lod.indices);
    }
    if (!textures_.empty())
        glDeleteTextures(static_cast<GLsizei>(textures_.size()), textures_.data());
    lods_.clear();
    textures_.clear();
    bones_.clear();
    morphs_.clear();
}

int CharacterModel::bone(const std::string& name) const
{
    for (std::size_t i = 0; i < bones_.size(); ++i) {
        if (bones_[i].name == name)
            return static_cast<int>(i);
    }
    return -1;
}

int CharacterModel::morph(const std::string& name) const
{
    for (std::size_t i = 0; i < morphs_.size(); ++i) {
        if (morphs_[i] == name)
            return static_cast<int>(i);
    }
    return -1;
}

int CharacterModel::triangles(int level) const
{
    return lods_.empty() ? 0 : lods_[static_cast<std::size_t>(std::clamp(level, 0, static_cast<int>(lods_.size()) - 1))].indexCount / 3;
}

void CharacterModel::skin(const Pose& pose, std::vector<glm::mat4>& globals) const
{
    globals.resize(bones_.size());
    static std::vector<glm::quat> turns; // memoire reprise d'un appel a l'autre
    static std::vector<glm::vec3> places;
    turns.resize(bones_.size());
    places.resize(bones_.size());
    for (std::size_t i = 0; i < bones_.size(); ++i) {
        const Bone& bone = bones_[i];
        const glm::quat own = i < pose.turns.size() ? pose.turns[i] : glm::quat(1, 0, 0, 0);
        if (bone.parent < 0) {
            turns[i] = own;
            places[i] = bone.head + (bone.name == "pelvis" ? pose.hips : glm::vec3(0.0f));
        } else {
            const std::size_t up = static_cast<std::size_t>(bone.parent);
            turns[i] = turns[up] * own;
            places[i] = places[up] + turns[up] * (bone.head - bones_[up].head);
        }
        glm::mat4 matrix = glm::mat4_cast(turns[i]);
        matrix[3] = glm::vec4(places[i] - glm::mat3(matrix) * bone.head, 1.0f);
        globals[i] = matrix;
    }
}

void CharacterInstance::init(const CharacterModel* model)
{
    model_ = model;
    pose.turns.assign(model->bones().size(), glm::quat(1, 0, 0, 0));
    faces.assign(model->morphs().size(), 0.0f);
    applied_.assign(faces.size(), 0.0f);
    level_ = 2;
    movesLevel_ = -1;
    moving_ = false;
    glGenBuffers(1, &bones_);
    glBindBuffer(GL_UNIFORM_BUFFER, bones_);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(kMostBones * sizeof(glm::mat4)), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glGenBuffers(1, &moves_);
}

void CharacterInstance::shutdown()
{
    glDeleteBuffers(1, &bones_);
    glDeleteBuffers(1, &moves_);
    bones_ = moves_ = 0;
    model_ = nullptr;
}

glm::vec3 CharacterInstance::center() const
{
    return glm::vec3(transform[3]) + glm::vec3(0.0f, 0.95f, 0.0f);
}

bool CharacterInstance::bone(const char* name, glm::vec3& place) const
{
    const int b = model_ ? model_->bone(name) : -1;
    if (b < 0 || globals_.size() != model_->bones().size())
        return false;
    const std::size_t i = static_cast<std::size_t>(b);
    place = glm::vec3(transform * globals_[i] * glm::vec4(model_->bones()[i].head, 1.0f));
    return true;
}

void CharacterInstance::phone(std::vector<BoxInstance>& out) const
{
    if (!model_ || globals_.size() != model_->bones().size() || !visible_)
        return;
    const auto at = [&](const std::string& name, glm::vec3& place) {
        const int b = model_->bone(name);
        if (b < 0)
            return false;
        const std::size_t i = static_cast<std::size_t>(b);
        place = glm::vec3(transform * globals_[i] * glm::vec4(model_->bones()[i].head, 1.0f));
        return true;
    };
    glm::vec3 left, right;
    if (!at("hand_l", left) || !at("hand_r", right))
        return;
    const std::string side = left.y > right.y ? "_l" : "_r";
    const glm::vec3 hand = left.y > right.y ? left : right;
    glm::vec3 middle, index, pinky, thumb;
    if (!at("middle_01" + side, middle) || !at("index_01" + side, index) || !at("pinky_01" + side, pinky) || !at("thumb_03" + side, thumb))
        return;
    const glm::vec3 fingers = glm::normalize(middle - hand);
    glm::vec3 across = index - pinky;
    across = glm::normalize(across - fingers * glm::dot(across, fingers));
    glm::vec3 palm = glm::cross(fingers, across);
    if (glm::dot(palm, thumb - hand) < 0.0f)
        palm = -palm;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(fingers, 0.0f);
    m[1] = glm::vec4(across, 0.0f);
    m[2] = glm::vec4(palm, 0.0f);
    m[3] = glm::vec4(middle - fingers * 0.01f + palm * 0.028f + across * 0.012f, 1.0f);
    out.push_back({glm::scale(m, {0.039f, 0.080f, 0.006f}), {0.10f, 0.10f, 0.11f, 0.3f}});
    m[3] += glm::vec4(palm * 0.0045f, 0.0f);
    out.push_back({glm::scale(m, {0.034f, 0.073f, 0.0025f}), {0.22f, 0.30f, 0.42f, 0.3f}});
}

void CharacterInstance::update(const glm::vec3& camera, const glm::vec4* planes)
{
    if (!model_ || !model_->loaded())
        return;
    const float away = glm::length(center() - camera);
    visible_ = away < kFar;
    const glm::vec3 middle = center();
    for (int i = 0; visible_ && planes && i < 6; ++i)
        visible_ = glm::dot(glm::vec3(planes[i]), middle) + planes[i].w > -1.5f;
    shadowed_ = away < 34.0f;
    if (!visible_ && !shadowed_)
        return;
    // Une marge autour des limites : pas d'hesitation entre deux niveaux.
    int wanted = level_;
    while (wanted > 0 && away < kLevels[wanted - 1] * 0.92f)
        --wanted;
    while (wanted < 2 && away > kLevels[wanted] * 1.08f)
        ++wanted;
    level_ = std::min(std::max(wanted, least_), static_cast<int>(model_->lods_.size()) - 1);

    model_->skin(pose, globals_);
    glBindBuffer(GL_UNIFORM_BUFFER, bones_);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(globals_.size() * sizeof(glm::mat4)), globals_.data());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    const CharacterModel::Lod& lod = model_->lods_[static_cast<std::size_t>(level_)];
    moving_ = visible_ && level_ < 2 && std::any_of(faces.begin(), faces.end(), [](float f) { return std::fabs(f) > 0.004f; });
    if (!moving_)
        return;
    bool changed = movesLevel_ != level_;
    for (std::size_t i = 0; i < faces.size(); ++i)
        changed = changed || std::fabs(faces[i] - applied_[i]) > 0.004f;
    if (!changed)
        return;
    applied_ = faces;
    movesLevel_ = level_;
    morphed_.assign(static_cast<std::size_t>(lod.vertexCount), glm::vec3(0.0f));
    for (std::size_t m = 0; m < faces.size(); ++m) {
        if (std::fabs(faces[m]) <= 0.004f)
            continue;
        for (const CharacterModel::Delta& d : lod.morphs[m])
            morphed_[d.vertex] += glm::vec3(d.move[0], d.move[1], d.move[2]) * faces[m];
    }
    glBindBuffer(GL_ARRAY_BUFFER, moves_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(morphed_.size() * sizeof(glm::vec3)), morphed_.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void CharacterInstance::draw(const Shader& shader, Pass pass) const
{
    if (!model_ || !(pass == Pass::Shadow ? shadowed_ : visible_) || !model_->loaded())
        return;
    const int level = pass == Pass::Shadow ? std::min(std::max(level_, 1) + 1, static_cast<int>(model_->lods_.size()) - 1) : level_;
    const CharacterModel::Lod& lod = model_->lods_[static_cast<std::size_t>(level)];
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, bones_);
    shader.set("uWorld", transform);
    glBindVertexArray(lod.vertexArray);
    if (pass != Pass::Shadow && moving_ && movesLevel_ == level_) {
        glBindBuffer(GL_ARRAY_BUFFER, moves_);
        glEnableVertexAttribArray(10);
        glVertexAttribPointer(10, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    } else {
        glDisableVertexAttribArray(10);
        glVertexAttrib3f(10, 0.0f, 0.0f, 0.0f);
    }
    if (pass == Pass::Shadow) { // toute la silhouette d'un coup
        glDrawElements(GL_TRIANGLES, lod.indexCount, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        return;
    }
    for (const CharacterModel::Part& part : lod.parts) {
        const bool cut = (part.flags & 1u) != 0;
        const bool blend = (part.flags & 2u) != 0;
        if (level_ >= 2 && (blend || part.count < 150))
            continue; // de loin : cils, dents et boutons ne se voient pas
        if ((pass == Pass::Blend) != blend || (!blend && (pass == Pass::Cut) != cut)) {
            continue;
        }
        {
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, model_->textures_[part.texture]);
            shader.set("uFlags", static_cast<int>(part.flags));
            shader.set("uRough", part.rough);
            if (cut || (part.flags & 16u) != 0)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);
        }
        glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT, offset(static_cast<std::size_t>(part.start) * sizeof(std::uint32_t)));
    }
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}

}
