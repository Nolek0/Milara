#include "render/Materials.h"

#include "core/Log.h"
#include "render/Shader.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace milara {

namespace {

// Extensions absentes du chargeur OpenGL, presentes sur PC et sur Switch.
constexpr GLenum kBc3Srgb = 0x8C4F; // GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT
constexpr GLenum kAnisotropy = 0x84FE; // GL_TEXTURE_MAX_ANISOTROPY_EXT
constexpr GLenum kMaxAnisotropy = 0x84FF;
constexpr float kWantedAnisotropy = 8.0f;

struct Header {
    char magic[4];
    std::uint32_t version;
    std::uint32_t size;
    std::uint32_t layers;
    std::uint32_t mips;
};
static_assert(sizeof(Header) == 20);

// BC3 et BC5 : 1 octet par pixel, tous les niveaux a la suite.
bool upload(std::ifstream& stream, const Header& h, GLenum format, GLuint& texture)
{
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    std::vector<char> bytes;
    for (std::uint32_t i = 0; i < h.mips; ++i) {
        const std::uint32_t size = std::max(h.size >> i, 1u);
        const std::size_t stored = std::max(size, 4u); // un bloc fait 4 pixels de cote
        bytes.resize(stored * stored * h.layers);
        if (!stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
            return false;
        glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, static_cast<GLint>(i), format, static_cast<GLsizei>(size),
            static_cast<GLsizei>(size), static_cast<GLsizei>(h.layers), 0, static_cast<GLsizei>(bytes.size()),
            bytes.data());
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(h.mips) - 1);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const bool ok = glGetError() == GL_NO_ERROR;
    GLfloat most = 1.0f;
    glGetFloatv(kMaxAnisotropy, &most);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, kAnisotropy, std::min(most, kWantedAnisotropy));
    if (glGetError() != GL_NO_ERROR)
        log::error("Filtrage anisotrope indisponible");
    else
        log::info("Filtrage anisotrope x%.0f, %u niveaux", static_cast<double>(std::min(most, kWantedAnisotropy)), h.mips);
    while (glGetError() != GL_NO_ERROR) {}
    return ok;
}

}

bool Materials::init(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    Header h;
    if (!stream || !stream.read(reinterpret_cast<char*>(&h), sizeof(h)) || std::memcmp(h.magic, "MILT", 4) != 0
        || h.version != 1 || h.size > 4096u || h.size == 0 || h.size % 4 != 0 || h.layers == 0 || h.layers > 64u
        || h.mips == 0 || h.mips > 13u || (h.size >> (h.mips - 1)) == 0) {
        log::error("Matieres illisibles : %s", path.c_str());
        return false;
    }
    while (glGetError() != GL_NO_ERROR) {}
    ready_ = upload(stream, h, kBc3Srgb, albedo_) && upload(stream, h, GL_COMPRESSED_RG_RGTC2, relief_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    if (ready_)
        log::info("Matieres : %u, en %u pixels", h.layers, h.size);
    else
        log::error("Matieres refusees par la carte graphique");
    return ready_;
}

void Materials::shutdown()
{
    glDeleteTextures(1, &albedo_);
    glDeleteTextures(1, &relief_);
    albedo_ = relief_ = 0;
    ready_ = false;
}

void Materials::bind(const Shader& shader) const
{
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, ready_ ? albedo_ : 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, ready_ ? relief_ : 0);
    glActiveTexture(GL_TEXTURE0);
    shader.set("uAlbedo", 1);
    shader.set("uRelief", 2);
    shader.set("uPhotos", ready_ ? 1.0f : 0.0f);
}

}
