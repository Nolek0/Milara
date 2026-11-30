#pragma once

#include <glad/glad.h>

namespace milara {

// Temps de la carte graphique, lu quelques images plus tard pour ne rien bloquer.
class GpuTimer {
public:
    void init();
    void shutdown();
    void begin();
    void end();
    float ms() const { return ms_; } // 0 tant que rien n'est mesure

private:
    static constexpr int kSize = 6;
    GLuint queries_[kSize] = {};
    int write_ = 0;
    int read_ = 0;
    int pending_ = 0;
    bool running_ = false;
    float ms_ = 0.0f;
};

}
