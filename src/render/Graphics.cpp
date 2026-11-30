#include "render/Graphics.h"

#include <algorithm>

namespace milara {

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
