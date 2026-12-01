#pragma once

#include <SDL.h>

#include <string>
#include <vector>

namespace milara {

// Temps passe dans chaque partie d'une image, pour le bilan de la mesure.
class Profile {
public:
    enum Part { Physics, People, Life, Stream, Props, Skin, Shadows, Cull, City, Crowd, Sight, Post, Hud, kParts };

    static void add(Part part, float ms) { sums()[part] += static_cast<double>(ms); }
    static void frame() { ++count(); }
    static void reset()
    {
        for (int i = 0; i < kParts; ++i)
            sums()[i] = 0.0;
        count() = 0;
    }
    static std::string text()
    {
        static const char* const names[kParts] = {"physique", "animations", "IA", "chargement", "objets", "os", "ombres", "tri", "ville", "foule", "occlusion", "effets", "affichage"};
        std::string out;
        char piece[48];
        for (int i = 0; i < kParts; ++i) {
            SDL_snprintf(piece, sizeof(piece), "%s%s %.2f", i ? "  " : "", names[i], sums()[i] / static_cast<double>(count() > 0 ? count() : 1));
            out += piece;
        }
        return out;
    }

    class Scope {
    public:
        explicit Scope(Part part) : part_(part), start_(SDL_GetPerformanceCounter()) {}
        ~Scope()
        {
            add(part_, static_cast<float>(SDL_GetPerformanceCounter() - start_) * 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency()));
        }

    private:
        Part part_;
        Uint64 start_;
    };

private:
    static double* sums()
    {
        static double values[kParts] = {};
        return values;
    }
    static int& count()
    {
        static int value = 0;
        return value;
    }
};

}
