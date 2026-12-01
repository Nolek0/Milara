#include "render/Model.h"

#include "core/Log.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

struct Header {
    char magic[4];
    std::uint32_t version;
    std::uint32_t vertices;
    std::uint32_t indices;
    float low[3];
    float high[3];
};
static_assert(sizeof(Header) == 40);
static_assert(sizeof(ModelData::Vertex) == 28);

const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

template <typename T>
bool readAll(std::istream& stream, std::vector<T>& out, std::size_t count)
{
    out.resize(count);
    stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count * sizeof(T)));
    return static_cast<bool>(stream);
}

}

bool ModelData::bounds(const std::string& path, glm::vec3& low, glm::vec3& high)
{
    std::ifstream stream(path, std::ios::binary);
    Header h;
    if (!stream || !stream.read(reinterpret_cast<char*>(&h), sizeof(h))
        || std::memcmp(h.magic, "MILM", 4) != 0 || h.version != 2)
        return false;
    low = {h.low[0], h.low[1], h.low[2]};
    high = {h.high[0], h.high[1], h.high[2]};
    return true;
}

bool ModelData::load(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream || !read(stream)) {
        log::error("Modele illisible : %s", path.c_str());
        return false;
    }
    return true;
}

bool ModelData::read(std::istream& stream)
{
    Header h;
    if (!stream.read(reinterpret_cast<char*>(&h), sizeof(h)) || std::memcmp(h.magic, "MILM", 4) != 0 || h.version != 2
        || h.vertices > 4000000u || h.indices > 12000000u)
        return false;
    low = {h.low[0], h.low[1], h.low[2]};
    high = {h.high[0], h.high[1], h.high[2]};
    bool ok = readAll(stream, vertices, h.vertices) && readAll(stream, indices, h.indices);
    ok = ok && std::all_of(indices.begin(), indices.end(), [&](unsigned i) { return i < h.vertices; });
    return ok;
}

bool GroundData::load(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[2] = {}; // version, taille
    float place[4] = {};
    if (!stream.read(magic, 4) || !stream.read(reinterpret_cast<char*>(head), sizeof(head))
        || !stream.read(reinterpret_cast<char*>(place), sizeof(place)) || std::memcmp(magic, "MILG", 4) != 0
        || head[0] != 2 || head[1] == 0 || head[1] > 2048u) {
        log::error("Carte du sol illisible : %s", path.c_str());
        return false;
    }
    size = static_cast<int>(head[1]);
    x = place[0];
    z = place[1];
    span = place[2];
    return readAll(stream, bytes, static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4);
}

void StaticModel::init(const ModelData& data)
{
    sent_ = BoxInstance{glm::mat4(0.0f), glm::vec4(0.0f)}; // nouveau tampon : plus rien d'envoye
    count_ = static_cast<GLsizei>(data.indices.size());
    center_ = (data.low + data.high) * 0.5f;
    radius_ = glm::length(data.high - data.low) * 0.5f;

    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertices_);
    glGenBuffers(1, &indices_);
    glGenBuffers(1, &instances_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.indices.size() * sizeof(unsigned)),
        data.indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, vertices_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(ModelData::Vertex)),
        data.vertices.data(), GL_STATIC_DRAW);
    constexpr GLsizei stride = sizeof(ModelData::Vertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(ModelData::Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, stride, offset(offsetof(ModelData::Vertex, normal)));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 2, GL_FLOAT, GL_FALSE, stride, offset(offsetof(ModelData::Vertex, uv)));
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(8, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, offset(offsetof(ModelData::Vertex, color)));
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    for (GLuint i = 0; i < 5; ++i) { // meme rangement que InstancedMesh
        glEnableVertexAttribArray(2 + i);
        glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, sizeof(BoxInstance), offset(i * sizeof(glm::vec4)));
        glVertexAttribDivisor(2 + i, 1);
    }
    glBindVertexArray(0);
}

void StaticModel::shutdown()
{
    glDeleteVertexArrays(1, &vertexArray_);
    glDeleteBuffers(1, &vertices_);
    glDeleteBuffers(1, &indices_);
    glDeleteBuffers(1, &instances_);
    count_ = 0;

    vertexArray_ = vertices_ = indices_ = instances_ = 0;
}

void StaticModel::share(GLuint instances) const
{
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    for (GLuint i = 0; i < 5; ++i)
        glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, sizeof(BoxInstance), offset(i * sizeof(glm::vec4)));
    glBindVertexArray(0);
}

void StaticModel::drawShared(int first, int count) const
{
    if (count <= 0 || !vertexArray_)
        return;
    glBindVertexArray(vertexArray_);
    glDrawElementsInstancedBaseInstance(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr, count, static_cast<GLuint>(first));
    glBindVertexArray(0);
}

void StaticModel::draw(const std::vector<BoxInstance>& instances) const
{
    if (instances.empty() || !vertexArray_)
        return;
    if (instances.size() != 1 || std::memcmp(&sent_, instances.data(), sizeof(BoxInstance)) != 0) {
        glBindBuffer(GL_ARRAY_BUFFER, instances_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(BoxInstance)),
            instances.data(), GL_STREAM_DRAW);
        sent_ = instances.size() == 1 ? instances.front() : BoxInstance{glm::mat4(0.0f), glm::vec4(0.0f)};
    }
    glBindVertexArray(vertexArray_);
    glDrawElementsInstanced(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(instances.size()));
    glBindVertexArray(0);
}

}
