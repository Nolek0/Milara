#pragma once

#include <string>
#include <vector>

namespace milara {

// Mesure longue : on rejoue le meme trajet et on note chaque image.
class Benchmark {
public:
    struct Report {
        float seconds = 0.0f;
        float fps = 0.0f;
        float worstMs = 0.0f;      // pire image
        float percentile99Ms = 0.0f;
        int frames = 0;
        int slowFrames = 0;        // plus de 25 % au-dessus de l'objectif
        float cpuMs = 0.0f;
        float waitMs = 0.0f;       // attente de l'ecran, pas comptee dans cpuMs
        float gpuMs = 0.0f;        // 0 si la mesure n'existe pas
        float gpuWorstMs = 0.0f;
        float averageScale = 1.0f;
        float lowestScale = 1.0f;
        bool modeChanged = false;  // dock branche ou debranche pendant la mesure
        bool passed = false;
    };

    void start(float seconds, int targetFps, bool docked);
    void cancel() { running_ = false; }
    // Renvoie vrai a l'image qui termine la mesure.
    bool add(float totalMs, float cpuMs, float gpuMs, float scale, bool docked,
        float waitMs = 0.0f);

    bool running() const { return running_; }
    float remaining() const { return length_ - elapsed_; }
    bool docked() const { return docked_; }
    int targetFps() const { return targetFps_; }
    Report report() const;
    std::vector<std::string> lines() const; // bilan en clair

private:
    static constexpr float kWarmUp = 3.0f; // les premieres images chargent encore

    std::vector<float> frames_;
    double cpuSum_ = 0.0;
    double gpuSum_ = 0.0;
    double waitSum_ = 0.0;
    double scaleSum_ = 0.0;
    float gpuWorst_ = 0.0f;
    float lowestScale_ = 1.0f;
    float length_ = 0.0f;
    float elapsed_ = 0.0f;
    float warmUp_ = 0.0f;
    int targetFps_ = 30;
    bool docked_ = false;
    bool modeChanged_ = false;
    bool running_ = false;
};

}
