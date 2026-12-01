#include "render/PostProcess.h"

#include "core/Log.h"

#include <algorithm>
#include <cmath>

namespace milara {

namespace {

bool makeTarget(GLuint& texture, GLuint& framebuffer, int width, int height, bool finished = false)
{
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    if (finished)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, width, height, 0, GL_RGB, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

}

bool PostProcess::init()
{
    glGenVertexArrays(1, &emptyArray_);
    return down_.load("screen.vert", "bloom_down.frag") && up_.load("screen.vert", "bloom_up.frag")
        && composite_.load("screen.vert", "composite.frag") && fxaa_.load("screen.vert", "fxaa.frag");
}

void PostProcess::shutdown()
{
    release();
    down_.destroy();
    up_.destroy();
    composite_.destroy();
    fxaa_.destroy();
    glDeleteVertexArrays(1, &emptyArray_);
}

void PostProcess::release()
{
    const auto remove = [](Level& level) {
        glDeleteFramebuffers(1, &level.framebuffer);
        glDeleteTextures(1, &level.texture);
        level = Level{};
    };
    remove(scene_);
    remove(final_);
    for (Level& level : bloom_)
        remove(level);
    glDeleteRenderbuffers(1, &depth_);
    depth_ = 0;
    outputWidth_ = outputHeight_ = 0;
}

bool PostProcess::allocate(int width, int height)
{
    release();
    scene_.width = width;
    scene_.height = height;
    bool ok = makeTarget(scene_.texture, scene_.framebuffer, width, height);
    final_.width = width;
    final_.height = height;
    ok = makeTarget(final_.texture, final_.framebuffer, width, height, true) && ok;
    glGenRenderbuffers(1, &depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, scene_.framebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    for (Level& level : bloom_) {
        width = std::max((width + 1) / 2, 1);
        height = std::max((height + 1) / 2, 1);
        level.width = width;
        level.height = height;
        ok = makeTarget(level.texture, level.framebuffer, width, height) && ok;
    }
    if (!ok)
        log::error("Image intermediaire impossible (%d x %d)", scene_.width, scene_.height);
    return ok;
}

bool PostProcess::begin(int outputWidth, int outputHeight, float scale)
{
    if (outputWidth < 1 || outputHeight < 1)
        return false; // fenetre reduite
    if (outputWidth != outputWidth_ || outputHeight != outputHeight_) {
        const bool ok = allocate(outputWidth, outputHeight);
        outputWidth_ = outputWidth;
        outputHeight_ = outputHeight;
        if (!ok)
            return false;
    }
    width_ = std::clamp(static_cast<int>(std::lround(static_cast<float>(outputWidth) * scale)), 1, outputWidth);
    height_ = std::clamp(static_cast<int>(std::lround(static_cast<float>(outputHeight) * scale)), 1, outputHeight);
    scene_.usedWidth = width_;
    scene_.usedHeight = height_;
    final_.usedWidth = width_;
    final_.usedHeight = height_;
    int w = width_;
    int h = height_;
    for (Level& level : bloom_) {
        w = std::max((w + 1) / 2, 1);
        h = std::max((h + 1) / 2, 1);
        level.usedWidth = w;
        level.usedHeight = h;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, scene_.framebuffer);
    glViewport(0, 0, width_, height_);
    return true;
}

void PostProcess::source(const Shader& shader, const Level& level) const
{
    const glm::vec2 size(level.width, level.height);
    const glm::vec2 used(level.usedWidth, level.usedHeight);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, level.texture);
    shader.set("uImage", 0);
    shader.set("uScale", used / size);
    shader.set("uLimit", (used - 0.5f) / size);
    shader.set("uTexel", 1.0f / size);
}

void PostProcess::triangle() const
{
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void PostProcess::finish(const Graphics& graphics)
{
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(emptyArray_);

    if (graphics.bloom) {
        down_.use();
        const Level* from = &scene_;
        for (int i = 0; i < kLevels; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloom_[i].framebuffer);
            glViewport(0, 0, bloom_[i].usedWidth, bloom_[i].usedHeight);
            source(down_, *from);
            down_.set("uThreshold", i == 0 ? 1.1f : 0.0f);
            triangle();
            from = &bloom_[i];
        }
        up_.use();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = kLevels - 1; i > 1; --i) { // le premier niveau ne sert qu'a reduire
            glBindFramebuffer(GL_FRAMEBUFFER, bloom_[i - 1].framebuffer);
            glViewport(0, 0, bloom_[i - 1].usedWidth, bloom_[i - 1].usedHeight);
            source(up_, bloom_[i]);
            triangle();
        }
        glDisable(GL_BLEND);
    }

    // Avec l'anticrenelage, l'image passe d'abord par une texture.
    glBindFramebuffer(GL_FRAMEBUFFER, graphics.antialiasing ? final_.framebuffer : 0);
    if (graphics.antialiasing)
        glViewport(0, 0, width_, height_);
    else
        glViewport(0, 0, outputWidth_, outputHeight_);
    composite_.use();
    source(composite_, scene_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom_[1].texture);
    composite_.set("uBloom", 1);
    composite_.set("uBloomScale",
        glm::vec2(bloom_[1].usedWidth, bloom_[1].usedHeight) / glm::vec2(bloom_[1].width, bloom_[1].height));
    composite_.set("uBloomStrength", graphics.bloom ? 0.072f : 0.0f);
    composite_.set("uGrading", graphics.grading ? 1.0f : 0.0f);
    triangle();
    if (graphics.antialiasing) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, outputWidth_, outputHeight_);
        fxaa_.use();
        source(fxaa_, final_);
        triangle();
    }
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
}

}
