#pragma once

#include <glad/glad.h>

#include <SDL.h>

#include <string>

namespace milara {

// Temps de la puce graphique pour chaque etape d'une image, lu quelques images plus tard.
class GpuPasses {
public:
    enum Part { Shadows, Depth, City, Props, Ground, People, Sight, Sky, Glass, Post, kParts };

    void init()
    {
        for (auto& set : queries_)
            glGenQueries(kParts + 1, set);
        ready_ = true;
    }
    void shutdown()
    {
        for (auto& set : queries_)
            glDeleteQueries(kParts + 1, set);
        ready_ = false;
    }
    void begin()
    {
        if (!ready_)
            return;
        write_ = (write_ + 1) % kSets;
        if (used_[write_]) { // cette mesure a quatre images
            GLuint done = 0;
            glGetQueryObjectuiv(queries_[write_][kParts], GL_QUERY_RESULT_AVAILABLE, &done);
            on_ = done != 0;
            if (!on_)
                return;
            GLuint64 at[kParts + 1] = {};
            for (int i = 0; i <= kParts; ++i)
                glGetQueryObjectui64v(queries_[write_][i], GL_QUERY_RESULT, &at[i]);
            for (int i = 0; i < kParts; ++i) {
                const float ms = at[i + 1] >= at[i] ? static_cast<float>(at[i + 1] - at[i]) / 1.0e6f : 0.0f;
                ms_[i] += (ms - ms_[i]) * 0.1f;
            }
        }
        on_ = true;
        next_ = 0;
        used_[write_] = true;
        glQueryCounter(queries_[write_][next_++], GL_TIMESTAMP);
    }
    void end(Part part) // fin d'une etape, dans l'ordre
    {
        if (!ready_ || !on_)
            return;
        while (next_ <= static_cast<int>(part) + 1)
            glQueryCounter(queries_[write_][next_++], GL_TIMESTAMP);
    }
    std::string text() const
    {
        static const char* const names[kParts] = {"ombres", "profondeur", "ville", "objets", "sol", "gens", "occlusion", "ciel", "vitres", "effets"};
        std::string out;
        char piece[40];
        for (int i = 0; i < kParts; ++i) {
            SDL_snprintf(piece, sizeof(piece), "%s%s %.2f", i ? "  " : "", names[i], static_cast<double>(ms_[i]));
            out += piece;
        }
        return out;
    }

private:
    static constexpr int kSets = 5;
    GLuint queries_[kSets][kParts + 1] = {};
    bool used_[kSets] = {};
    float ms_[kParts] = {};
    int write_ = 0;
    int next_ = 0;
    bool on_ = false;
    bool ready_ = false;
};

}
