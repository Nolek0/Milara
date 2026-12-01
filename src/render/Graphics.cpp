#include "render/Graphics.h"

#include <algorithm>

namespace milara {

void AutoQuality::update(float workMs, float totalMs, int targetFps)
{
    const float budget = 1000.0f / static_cast<float>(targetFps);
    workSum_ += workMs;
    late_ += totalMs > budget * 1.2f ? 1 : 0;
    if (++count_ < kWindow)
        return;
    const float work = workSum_ / kWindow;
    const int late = late_;
    workSum_ = 0.0f;
    late_ = count_ = 0;
    if (work > budget * 0.90f) { // trop de calcul ; si c'est l'image qui coute, la resolution baisse
        level_ = std::min(level_ + 1, 4);
        calm_ = 0;
    } else if (work < budget * 0.60f && late <= 2) {
        if (++calm_ >= 6) { // 6 secondes tranquilles
            level_ = std::max(level_ - 1, 0);
            calm_ = 0;
        }
    } else {
        calm_ = 0;
    }
}

Quality AutoQuality::quality() const
{
    static const Quality levels[5] = {{1.0f, 1.0f, 1.0f}, {0.95f, 0.9f, 0.8f}, {0.90f, 0.82f, 0.65f}, {0.84f, 0.75f, 0.5f}, {0.78f, 0.68f, 0.4f}};
    return levels[level_];
}

void DynamicResolution::update(float gpuMs, float totalMs, int targetFps, bool docked)
{
    const float low = minimum(docked);
    scale_ = std::clamp(scale_, low, 1.0f);

    const float budget = 1000.0f / static_cast<float>(targetFps);
    gpuSum_ += gpuMs;
    late_ += totalMs > budget * 1.25f ? 1 : 0;
    if (++count_ < kWindow)
        return;
    const float gpu = gpuSum_ / kWindow;
    const int late = late_;
    gpuSum_ = 0.0f;
    late_ = count_ = 0;

    const bool tooSlow = gpu > 0.0f ? gpu > budget * 0.85f : late >= 4;
    const bool easy = gpu > 0.0f ? gpu < budget * 0.65f : late == 0;
    if (tooSlow) {
        scale_ = std::max(scale_ - 0.05f, low);
        calm_ = 0;
    } else if (easy) {
        // Remonte seulement apres 2 secondes calmes, pour ne pas osciller.
        if (++calm_ >= 4) {
            scale_ = std::min(scale_ + 0.05f, 1.0f);
            calm_ = 0;
        }
    } else {
        calm_ = 0;
    }
}

}
