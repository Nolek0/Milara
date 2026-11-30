#include "demo_world.h"
#include <algorithm>
#include <cmath>

namespace mai {

bool pointInPolygon(Vec2 p, const std::vector<Vec2>& poly) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Vec2 &a = poly[i], &b = poly[j];
        if ((a.z > p.z) != (b.z > p.z) && p.x < (b.x - a.x) * (p.z - a.z) / (b.z - a.z) + a.x) in = !in;
    }
    return in;
}

DemoWorld::DemoWorld(const CityMap* map) : map_(map) {
    origin_ = map->minCorner - Vec2(200, 200);
    Vec2 size = map->maxCorner - map->minCorner + Vec2(400, 400);
    gw_ = int(size.x / cell_) + 1;
    gh_ = int(size.z / cell_) + 1;
    grid_.resize(size_t(gw_) * gh_);
    buildingGrid_.resize(size_t(gw_) * gh_);
    lampGrid_.assign(size_t(gw_) * gh_ * 4, 0); // grille de lampadaires plus fine (10 m)
    auto addEdge = [&](Vec2 a, Vec2 b, float h) {
        uint32_t id = uint32_t(edges_.size());
        edges_.push_back({a, b, h});
        Vec2 lo(minf(a.x, b.x), minf(a.z, b.z)), hi(maxf(a.x, b.x), maxf(a.z, b.z));
        int x0 = int((lo.x - origin_.x) / cell_), x1 = int((hi.x - origin_.x) / cell_);
        int z0 = int((lo.z - origin_.z) / cell_), z1 = int((hi.z - origin_.z) / cell_);
        for (int z = std::max(0, z0); z <= std::min(gh_ - 1, z1); ++z)
            for (int x = std::max(0, x0); x <= std::min(gw_ - 1, x1); ++x) grid_[cellIndex(x, z)].push_back(id);
    };
    for (size_t bi = 0; bi < map->buildings.size(); ++bi) {
        const auto& b = map->buildings[bi];
        const auto& o = b.outline;
        Vec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
        for (size_t i = 0; i < o.size(); ++i) {
            addEdge(o[i], o[(i + 1) % o.size()], b.height);
            lo = {minf(lo.x, o[i].x), minf(lo.z, o[i].z)};
            hi = {maxf(hi.x, o[i].x), maxf(hi.z, o[i].z)};
        }
        int x0 = int((lo.x - origin_.x) / cell_), x1 = int((hi.x - origin_.x) / cell_);
        int z0 = int((lo.z - origin_.z) / cell_), z1 = int((hi.z - origin_.z) / cell_);
        for (int z = std::max(0, z0); z <= std::min(gh_ - 1, z1); ++z)
            for (int x = std::max(0, x0); x <= std::min(gw_ - 1, x1); ++x) buildingGrid_[cellIndex(x, z)].push_back(uint32_t(bi));
    }
    // Lampadaires : toutes les rues (sauf ruelles de service) sont éclairées la nuit.
    float lc = cell_ * 0.5f;
    int lw = gw_ * 2;
    for (const auto& r : map->roads) {
        if (r.kind == "service") continue;
        for (size_t i = 0; i + 1 < r.pts.size(); ++i) {
            Vec2 a = r.pts[i], b = r.pts[i + 1];
            int n = int(dist(a, b) / 4) + 1;
            for (int k = 0; k <= n; ++k) {
                Vec2 p = lerp(a, b, float(k) / n);
                int cx = int((p.x - origin_.x) / lc), cz = int((p.z - origin_.z) / lc);
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int x = cx + dx, z = cz + dz;
                        if (x >= 0 && z >= 0 && x < lw && z < gh_ * 2) lampGrid_[size_t(z) * lw + x] = 1;
                    }
            }
        }
    }
    stamp_.assign(edges_.size(), 0);
    player_.position = {0, 0, 0};
}

RayResult DemoWorld::raycast(const Vec3& from, const Vec3& to) const {
    ++rays_;
    RayResult res;
    Vec2 a = flat(from), b = flat(to);
    float len = dist(a, b);
    if (len < 1e-4f) return res;
    ++stampId_;
    if (stampId_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0); stampId_ = 1; }
    // Parcours de la grille le long du rayon (pas d'un demi-carreau).
    int steps = int(len / (cell_ * 0.5f)) + 1;
    float best = 2.f;
    for (int s = 0; s <= steps; ++s) {
        Vec2 p = lerp(a, b, float(s) / steps);
        int cx = int((p.x - origin_.x) / cell_), cz = int((p.z - origin_.z) / cell_);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                int x = cx + dx, z = cz + dz;
                if (x < 0 || z < 0 || x >= gw_ || z >= gh_) continue;
                for (uint32_t id : grid_[cellIndex(x, z)]) {
                    if (stamp_[id] == stampId_) continue;
                    stamp_[id] = stampId_;
                    const Edge& e = edges_[id];
                    float t, u;
                    if (!segmentIntersect(a, b, e.a, e.b, &t, &u)) continue;
                    float y = lerpf(from.y, to.y, t);
                    if (y > e.height) continue; // le rayon passe au-dessus du toit
                    best = minf(best, t);
                }
            }
        if (best <= float(s + 1) / steps) break; // touché avant la suite du parcours
    }
    if (best <= 1.f) {
        res.blocked = true;
        res.distance = best * len;
    }
    return res;
}

bool DemoWorld::insideBuilding(Vec2 p) const {
    int cx = int((p.x - origin_.x) / cell_), cz = int((p.z - origin_.z) / cell_);
    if (cx < 0 || cz < 0 || cx >= gw_ || cz >= gh_) return false;
    for (uint32_t bi : buildingGrid_[cellIndex(cx, cz)])
        if (pointInPolygon(p, map_->buildings[bi].outline)) return true;
    return false;
}

float DemoWorld::lightLevel(const Vec3& p) const {
    float day = clock_ ? clock_->daylight() : 1.f;
    float lc = cell_ * 0.5f;
    int cx = int((p.x - origin_.x) / lc), cz = int((p.z - origin_.z) / lc);
    bool lamp = cx >= 0 && cz >= 0 && cx < gw_ * 2 && cz < gh_ * 2 && lampGrid_[size_t(cz) * gw_ * 2 + cx];
    float night = lamp ? 0.55f : 0.12f;
    float l = maxf(day, night);
    if (weather_.kind == Weather::Storm || weather_.kind == Weather::Rain) l *= 0.85f;
    return l;
}

bool DemoWorld::visibleToCamera(const Vec3& p, float radius) const {
    Vec2 fwd = dirOf(player_.heading);
    Vec3 cam = player_.position - lift(fwd, 0) * 5.f + Vec3(0, 3, 0);
    Vec2 d = flat(p) - flat(cam);
    float l = length(d);
    if (l > 220.f + radius) return false;
    if (l < 3.f + radius) return true;
    float cosA = dot(d / l, fwd);
    float halfFov = 0.95f; // ~ 54° de demi-angle horizontal (16:9, 60° vertical)
    if (cosA < std::cos(halfFov) - radius / l) return false;
    return !raycast(cam, p + Vec3(0, 1.0f, 0)).blocked;
}

void DemoWorld::drawMap(Canvas& c, bool night) const {
    Color water = night ? Color{18, 32, 52} : Color{150, 190, 215};
    Color park = night ? Color{24, 40, 28} : Color{190, 215, 170};
    Color road = night ? Color{70, 70, 78} : Color{255, 255, 255};
    Color alley = night ? Color{55, 55, 62} : Color{236, 232, 226};
    Color bld = night ? Color{38, 36, 44} : Color{200, 190, 178};
    Color hw = night ? Color{110, 96, 60} : Color{246, 206, 120};
    for (const auto& w : map_->waters) c.polygon(w.outline, water);
    for (const auto& k : map_->canals) for (size_t i = 0; i + 1 < k.pts.size(); ++i) c.line(k.pts[i], k.pts[i + 1], 18.f, water);
    for (const auto& p : map_->parks) c.polygon(p.outline, park);
    for (const auto& r : map_->roads)
        for (size_t i = 0; i + 1 < r.pts.size(); ++i)
            c.line(r.pts[i], r.pts[i + 1], r.width, r.kind == "service" || r.kind == "pedestrian" ? alley : road);
    for (const auto& b : map_->buildings) c.polygon(b.outline, bld);
    for (const auto& r : map_->ramps) for (size_t i = 0; i + 1 < r.pts.size(); ++i) c.line(r.pts[i], r.pts[i + 1], 8.f, hw);
    for (const auto& h : map_->highways) for (size_t i = 0; i + 1 < h.pts.size(); ++i) c.line(h.pts[i], h.pts[i + 1], h.width, hw);
}

} // namespace mai
