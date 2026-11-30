// Milara — compteur de temps et d'opérations par système d'IA.
// Le Mac est bien plus rapide que la Switch : on compte aussi des « opérations »
// (rayons, nœuds de chemin explorés, voisins testés...) pour estimer le coût sur Switch.
#pragma once
#include <chrono>
#include <cstdint>

namespace mai {

enum class AiSystem : uint8_t {
    Events, Perception, Decision, Pathfinding, PedMovement, CarMovement,
    Traffic, Population, Police, Combat, Total, Count
};

const char* systemName(AiSystem s);

class Profiler {
public:
    struct Stat {
        double msFrame = 0, msTotal = 0, msMax = 0;
        uint64_t opsFrame = 0, opsTotal = 0, opsMax = 0;
    };

    void beginFrame() {
        for (auto& s : stats_) { s.msFrame = 0; s.opsFrame = 0; }
    }
    void endFrame() {
        ++frames_;
        for (auto& s : stats_) {
            s.msTotal += s.msFrame;
            s.opsTotal += s.opsFrame;
            if (s.msFrame > s.msMax) s.msMax = s.msFrame;
            if (s.opsFrame > s.opsMax) s.opsMax = s.opsFrame;
        }
    }
    void addTime(AiSystem s, double ms) { stats_[int(s)].msFrame += ms; }
    void addOps(AiSystem s, uint64_t n) { stats_[int(s)].opsFrame += n; }
    const Stat& stat(AiSystem s) const { return stats_[int(s)]; }
    uint64_t frames() const { return frames_; }
    double avgMs(AiSystem s) const { return frames_ ? stats_[int(s)].msTotal / double(frames_) : 0; }
    double avgOps(AiSystem s) const { return frames_ ? double(stats_[int(s)].opsTotal) / double(frames_) : 0; }

    // Estimation du coût sur un cœur Cortex-A57 à partir des opérations comptées.
    // Valeur volontairement pessimiste (réglée dans docs/ia-pnj.md).
    static constexpr double kSwitchNsPerOp = 60.0;

private:
    Stat stats_[int(AiSystem::Count)];
    uint64_t frames_ = 0;
};

// Mesure de temps d'un bloc : { ScopedTimer t(prof, AiSystem::Perception); ... }
class ScopedTimer {
public:
    ScopedTimer(Profiler* p, AiSystem s) : p_(p), s_(s), start_(std::chrono::steady_clock::now()) {}
    ~ScopedTimer() {
        if (!p_) return;
        auto d = std::chrono::steady_clock::now() - start_;
        p_->addTime(s_, std::chrono::duration<double, std::milli>(d).count());
    }

private:
    Profiler* p_;
    AiSystem s_;
    std::chrono::steady_clock::time_point start_;
};

} // namespace mai
