#include "core/Benchmark.h"

#include "core/Profile.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace milara {

void Benchmark::start(float seconds, int targetFps, bool docked)
{
    *this = Benchmark{};
    length_ = seconds;
    targetFps_ = targetFps;
    docked_ = docked;
    frames_.reserve(static_cast<std::size_t>(seconds * 62.0f));
    running_ = true;
}

bool Benchmark::add(float totalMs, float cpuMs, float gpuMs, float scale, bool docked,
    float waitMs)
{
    if (!running_)
        return false;
    if (warmUp_ < kWarmUp) {
        warmUp_ += totalMs / 1000.0f;
        Profile::reset();
        return false;
    }
    modeChanged_ = modeChanged_ || docked != docked_;
    frames_.push_back(totalMs);
    Profile::frame();
    cpuSum_ += cpuMs;
    gpuSum_ += gpuMs;
    waitSum_ += waitMs;
    scaleSum_ += scale;
    gpuWorst_ = std::max(gpuWorst_, gpuMs);
    lowestScale_ = std::min(lowestScale_, scale);
    elapsed_ += totalMs / 1000.0f;
    if (elapsed_ < length_)
        return false;
    running_ = false;
    return true;
}

Benchmark::Report Benchmark::report() const
{
    Report r;
    r.frames = static_cast<int>(frames_.size());
    if (frames_.empty())
        return r;
    const float budget = 1000.0f / static_cast<float>(targetFps_);
    std::vector<float> sorted = frames_;
    std::sort(sorted.begin(), sorted.end());
    const double count = static_cast<double>(r.frames);
    r.seconds = elapsed_;
    r.fps = static_cast<float>(count / static_cast<double>(elapsed_));
    r.worstMs = sorted.back();
    r.percentile99Ms = sorted[static_cast<std::size_t>(count * 0.99)];
    r.slowFrames = static_cast<int>(std::count_if(frames_.begin(), frames_.end(),
        [=](float ms) { return ms > budget * 1.25f; }));
    r.cpuMs = static_cast<float>(cpuSum_ / count);
    r.waitMs = static_cast<float>(waitSum_ / count);
    r.gpuMs = static_cast<float>(gpuSum_ / count);
    r.gpuWorstMs = gpuWorst_;
    r.averageScale = static_cast<float>(scaleSum_ / count);
    r.lowestScale = lowestScale_;
    r.modeChanged = modeChanged_;
    const float comfortable = budget * 0.6f; // 20 ms a 30 FPS
    r.passed = !modeChanged_ && r.fps >= static_cast<float>(targetFps_) * 0.985f
        && r.slowFrames * 200 <= r.frames && r.cpuMs < comfortable && r.gpuMs < comfortable;
    return r;
}

std::vector<std::string> Benchmark::lines() const
{
    const Report r = report();
    std::vector<std::string> out;
    const auto line = [&](const char* format, ...) {
        char text[160];
        va_list args;
        va_start(args, format);
        std::vsnprintf(text, sizeof(text), format, args);
        va_end(args);
        out.emplace_back(text);
    };
    line("%s   mode %s   %d s   objectif %d FPS", r.passed ? "RÉUSSI" : "À AMÉLIORER",
        docked_ ? "dock" : "portable", static_cast<int>(r.seconds + 0.5f), targetFps_);
    line("FPS moyens        %.2f", static_cast<double>(r.fps));
    line("Images lentes     %d sur %d (%.2f %%)", r.slowFrames, r.frames,
        r.frames ? 100.0 * r.slowFrames / r.frames : 0.0);
    line("Pire image        %.1f ms   99 %% sous %.1f ms",
        static_cast<double>(r.worstMs), static_cast<double>(r.percentile99Ms));
    line("Processeur        %.2f ms en moyenne   attente écran %.2f ms",
        static_cast<double>(r.cpuMs), static_cast<double>(r.waitMs));
    if (r.gpuWorstMs > 0.0f)
        line("Carte graphique   %.2f ms en moyenne   pire %.2f ms",
            static_cast<double>(r.gpuMs), static_cast<double>(r.gpuWorstMs));
    else
        line("Carte graphique   mesure indisponible");
    line("Résolution        %d %% en moyenne   minimum %d %%", static_cast<int>(r.averageScale * 100.0f + 0.5f),
        static_cast<int>(r.lowestScale * 100.0f + 0.5f));
    const std::string parts = "Détail (ms)       " + Profile::text();
    out.push_back(parts);
    if (r.modeChanged)
        line("Attention : dock branché ou débranché pendant la mesure, à refaire");
    return out;
}

}
