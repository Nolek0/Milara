#include "core/FrameStats.h"

#include <algorithm>

namespace milara {

void FrameStats::add(float totalMs, float workMs)
{
    total_[next_] = totalMs;
    work_[next_] = workMs;
    next_ = (next_ + 1) % kSize;
    count_ = std::min(count_ + 1, kSize);
}

float FrameStats::fps() const
{
    float sum = 0.0f;
    for (std::size_t i = 0; i < count_; ++i)
        sum += total_[i];
    return sum > 0.0f ? 1000.0f * static_cast<float>(count_) / sum : 0.0f;
}

float FrameStats::averageWorkMs() const
{
    float sum = 0.0f;
    for (std::size_t i = 0; i < count_; ++i)
        sum += work_[i];
    return count_ > 0 ? sum / static_cast<float>(count_) : 0.0f;
}

float FrameStats::worstTotalMs() const
{
    float worst = 0.0f;
    for (std::size_t i = 0; i < count_; ++i)
        worst = std::max(worst, total_[i]);
    return worst;
}

}
