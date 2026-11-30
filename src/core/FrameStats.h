#pragma once

#include <array>
#include <cstddef>

namespace milara {

// Temps des 120 dernieres images. "total" est le temps entre deux images,
// "work" est le temps de calcul sans l'attente de l'ecran.
class FrameStats {
public:
    void add(float totalMs, float workMs);

    float fps() const;
    float averageWorkMs() const;
    float worstTotalMs() const;

private:
    static constexpr std::size_t kSize = 120;
    std::array<float, kSize> total_{};
    std::array<float, kSize> work_{};
    std::size_t next_ = 0;
    std::size_t count_ = 0;
};

}
