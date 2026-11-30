#pragma once

#include "render/Graphics.h"
#include "render/Shader.h"

namespace milara {

// L'image est dessinee dans une texture, puis passe par le bloom et les couleurs.
class PostProcess {
public:
    bool init();
    void shutdown();
    bool begin(int outputWidth, int outputHeight, float scale); // dessiner la scene apres
    void finish(const Graphics& graphics);                      // affiche a l'ecran

    int renderWidth() const { return width_; }
    int renderHeight() const { return height_; }

private:
    static constexpr int kLevels = 4;
    struct Level {
        GLuint texture = 0;
        GLuint framebuffer = 0;
        int width = 0;  // taille allouee
        int height = 0;
        int usedWidth = 0; // partie utilisee a la resolution du moment
        int usedHeight = 0;
    };

    bool allocate(int width, int height);
    void release();
    void source(const Shader& shader, const Level& level) const;
    void triangle() const;

    Shader down_;
    Shader up_;
    Shader composite_;
    Shader fxaa_;
    Level scene_;
    Level final_; // image finie, avant l'anticrenelage
    Level bloom_[kLevels];
    GLuint depth_ = 0;
    GLuint emptyArray_ = 0;
    int outputWidth_ = 0;
    int outputHeight_ = 0;
    int width_ = 0;
    int height_ = 0;
};

}
