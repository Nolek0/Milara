// Milara — un « faux jeu » qui implémente WorldView sur Mac, à partir de data/ville.json.
// Sert aux tests et aux images vues du dessus. Le vrai jeu fournira sa propre version.
#pragma once
#include "canvas.h"
#include "city_map.h"
#include "milara_ai/clock.h"
#include "milara_ai/world_view.h"
#include <vector>

namespace mai {

class DemoWorld : public WorldView {
public:
    explicit DemoWorld(const CityMap* map);

    // WorldView
    RayResult raycast(const Vec3& from, const Vec3& to) const override;
    float groundHeight(float x, float z) const override { return 0.f; }
    float lightLevel(const Vec3& p) const override;
    PlayerState player() const override { return player_; }
    bool visibleToCamera(const Vec3& p, float radius) const override;
    WeatherState weather() const override { return weather_; }
    int drainEvents(GameEvent* out, int maxCount) override { return events_.drain(out, maxCount); }

    // Pilotage par les tests.
    PlayerState& playerMut() { return player_; }
    void setWeather(WeatherState w) { weather_ = w; }
    void setClock(const WorldClock* c) { clock_ = c; }
    void push(const GameEvent& e) { events_.push(e); }
    uint64_t raycastCount() const { return rays_; }
    bool insideBuilding(Vec2 p) const;
    const CityMap& map() const { return *map_; }

    // Dessin de la carte (fond des images).
    void drawMap(Canvas& c, bool night = false) const;

private:
    struct Edge { Vec2 a, b; float height; };
    const CityMap* map_;
    const WorldClock* clock_ = nullptr;
    PlayerState player_;
    WeatherState weather_;
    EventQueue<512> events_;
    std::vector<Edge> edges_;
    std::vector<std::vector<uint32_t>> grid_;
    std::vector<uint8_t> lampGrid_;
    std::vector<std::vector<uint32_t>> buildingGrid_;
    float cell_ = 20.f;
    int gw_ = 0, gh_ = 0;
    Vec2 origin_;
    mutable uint64_t rays_ = 0;
    mutable std::vector<uint32_t> stamp_;
    mutable uint32_t stampId_ = 0;

    int cellIndex(int cx, int cz) const { return cz * gw_ + cx; }
};

bool pointInPolygon(Vec2 p, const std::vector<Vec2>& poly);

} // namespace mai
