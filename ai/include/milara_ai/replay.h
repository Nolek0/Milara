// Milara — rejeu : enregistrer tout ce que le jeu donne à l'IA (Luca, météo, heure, événements),
// puis le rejouer à l'identique pour reproduire un bug. La géométrie (rayons, caméra) vient
// toujours du jeu : elle ne change pas d'une partie à l'autre.
#pragma once
#include "world_view.h"
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

struct ReplayFrame {
    float dt = 0;
    double hour = 12;
    int day = 0;
    PlayerState player;
    WeatherState weather;
    std::vector<GameEvent> events;
};

struct Recording {
    uint64_t seed = 0;
    std::string note;              // description libre (scénario, version)
    std::vector<ReplayFrame> frames;
    bool save(const std::string& path) const;
    bool load(const std::string& path);
};

// S'intercale entre le vrai WorldView du jeu et l'IA, et enregistre.
class RecordingView : public WorldView {
public:
    RecordingView(WorldView* inner, uint64_t seed) : inner_(inner) { rec.seed = seed; }
    // À appeler au début de chaque image, avant AiWorld::update.
    void beginFrame(float dt, double hour, int day);
    RayResult raycast(const Vec3& a, const Vec3& b) const override { return inner_->raycast(a, b); }
    float groundHeight(float x, float z) const override { return inner_->groundHeight(x, z); }
    float lightLevel(const Vec3& p) const override { return inner_->lightLevel(p); }
    PlayerState player() const override { return inner_->player(); }
    bool visibleToCamera(const Vec3& p, float r) const override { return inner_->visibleToCamera(p, r); }
    WeatherState weather() const override { return inner_->weather(); }
    int drainEvents(GameEvent* out, int maxCount) override;
    Recording rec;

private:
    WorldView* inner_;
};

// Rejoue un enregistrement. geometry fournit les rayons, la lumière et la caméra.
class ReplayView : public WorldView {
public:
    ReplayView(WorldView* geometry, const Recording* rec) : geo_(geometry), rec_(rec) {}
    // Passe à l'image suivante. Faux à la fin.
    bool nextFrame();
    const ReplayFrame& frame() const { return rec_->frames[size_t(index_)]; }
    RayResult raycast(const Vec3& a, const Vec3& b) const override { return geo_->raycast(a, b); }
    float groundHeight(float x, float z) const override { return geo_->groundHeight(x, z); }
    float lightLevel(const Vec3& p) const override { return geo_->lightLevel(p); }
    PlayerState player() const override { return frame().player; }
    bool visibleToCamera(const Vec3& p, float r) const override { return geo_->visibleToCamera(p, r); }
    WeatherState weather() const override { return frame().weather; }
    int drainEvents(GameEvent* out, int maxCount) override;

private:
    WorldView* geo_;
    const Recording* rec_;
    int index_ = -1;
    bool drained_ = false;
};

} // namespace mai
