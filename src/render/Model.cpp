#include "render/Model.h"

#include "core/Log.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

// Extensions absentes du chargeur OpenGL, presentes sur PC et sur Switch.
constexpr GLenum kBc3Srgb = 0x8C4F; // GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT
constexpr GLenum kAnisotropy = 0x84FE; // GL_TEXTURE_MAX_ANISOTROPY_EXT

struct Header {
    char magic[4];
    std::uint32_t version;
    std::uint32_t vertices;
    std::uint32_t indices;
    std::uint32_t textureSize;
    std::uint32_t mips;
    float low[3];
    float high[3];
};
static_assert(sizeof(Header) == 48);
static_assert(sizeof(ModelData::Vertex) == 28);

const void* offset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

template <typename T>
bool readAll(std::ifstream& stream, std::vector<T>& out, std::size_t count)
{
    out.resize(count);
    stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count * sizeof(T)));
    return static_cast<bool>(stream);
}

}

bool ModelData::load(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    Header h;
    if (!stream || !stream.read(reinterpret_cast<char*>(&h), sizeof(h))
        || std::memcmp(h.magic, "MILM", 4) != 0 || h.version != 1
        || h.vertices > 4000000u || h.indices > 12000000u || h.textureSize > 4096u
        || h.textureSize == 0 || h.textureSize % 4 != 0 || h.mips == 0 || h.mips > 12u) {
        log::error("Modele illisible : %s", path.c_str());
        return false;
    }
    low = {h.low[0], h.low[1], h.low[2]};
    high = {h.high[0], h.high[1], h.high[2]};
    bool ok = readAll(stream, vertices, h.vertices) && readAll(stream, indices, h.indices);
    mips.resize(h.mips);
    std::size_t size = h.textureSize;
    for (Mip& mip : mips) {
        mip.size = static_cast<int>(size);
        ok = ok && size >= 4 && readAll(stream, mip.bytes, size * size); // BC3 : 1 octet par pixel
        size /= 2;
    }
    ok = ok && std::all_of(indices.begin(), indices.end(), [&](unsigned i) { return i < h.vertices; });
    if (!ok)
        log::error("Modele abime : %s", path.c_str());
    return ok;
}

bool StaticModel::init(const ModelData& data)
{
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

    while (glGetError() != GL_NO_ERROR) {}
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    for (std::size_t i = 0; i < data.mips.size(); ++i) {
        const ModelData::Mip& mip = data.mips[i];
        glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), kBc3Srgb, mip.size, mip.size, 0,
            static_cast<GLsizei>(mip.bytes.size()), mip.bytes.data());
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(data.mips.size()) - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const bool ok = glGetError() == GL_NO_ERROR;
    if (!ok)
        log::error("Texture compressee refusee par la carte graphique");
    glTexParameterf(GL_TEXTURE_2D, kAnisotropy, 4.0f);
    while (glGetError() != GL_NO_ERROR) {} // sans anisotropie, tant pis
    glBindTexture(GL_TEXTURE_2D, 0);
    return ok;
}

void StaticModel::shutdown()
{
    glDeleteVertexArrays(1, &vertexArray_);
    glDeleteBuffers(1, &vertices_);
    glDeleteBuffers(1, &indices_);
    glDeleteBuffers(1, &instances_);
    glDeleteTextures(1, &texture_);
    vertexArray_ = vertices_ = indices_ = instances_ = texture_ = 0;
}

void StaticModel::draw(const std::vector<BoxInstance>& instances, bool withTexture) const
{
    if (instances.empty() || !vertexArray_)
        return;
    if (withTexture) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindBuffer(GL_ARRAY_BUFFER, instances_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(BoxInstance)),
        instances.data(), GL_STREAM_DRAW);
    glBindVertexArray(vertexArray_);
    glDrawElementsInstanced(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(instances.size()));
    glBindVertexArray(0);
}

}
