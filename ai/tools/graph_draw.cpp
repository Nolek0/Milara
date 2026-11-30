#include "graph_draw.h"
#include <cstring>

namespace mai {

Color poiColor(PoiType t) {
    switch (t) {
        case PoiType::Home: return {150, 150, 160};
        case PoiType::Shop: return {80, 150, 255};
        case PoiType::Cafe: return {190, 120, 60};
        case PoiType::Restaurant: return {255, 140, 40};
        case PoiType::Bar: return {220, 60, 160};
        case PoiType::Office: return {60, 200, 220};
        case PoiType::Warehouse: return {120, 100, 70};
        case PoiType::Church: return {255, 240, 120};
        case PoiType::Club: return {170, 60, 255};
        case PoiType::Hotel: return {255, 200, 200};
        case PoiType::Park: case PoiType::Bench: return {60, 170, 60};
        case PoiType::Square: return {255, 255, 255};
        case PoiType::BusStop: return {255, 220, 0};
        case PoiType::TaxiStand: return {255, 230, 80};
        case PoiType::Parking: return {90, 90, 200};
        default: return {200, 200, 200};
    }
}

Color roadColor(RoadKind k) {
    switch (k) {
        case RoadKind::Pedestrian: return {235, 215, 190};
        case RoadKind::Service: case RoadKind::Living: return {175, 175, 175};
        case RoadKind::Residential: return {255, 255, 255};
        case RoadKind::Tertiary: return {255, 250, 200};
        case RoadKind::Secondary: case RoadKind::Link: return {250, 220, 140};
        case RoadKind::Ramp: case RoadKind::Highway: return {235, 150, 90};
        default: return {255, 255, 255};
    }
}

void drawGraph(Canvas& c, const NavGraph& g, bool details, bool pois) {
    float ppm = c.pixelsPerMeter();
    for (int pass = 0; pass < 2; ++pass)
        for (uint32_t e = 0; e < g.edges.size(); ++e) {
            const NavEdge& ed = g.edges[e];
            bool elevated = ed.flags & EdgeElevated;
            if ((pass == 1) != elevated) continue; // autoroutes par-dessus
            Color col = roadColor(RoadKind(ed.kind));
            if (ed.flags & EdgeIsolated) col = {255, 0, 200};
            float w = details ? ed.width : maxf(ed.width, 2.5f / ppm);
            for (uint32_t k = 0; k + 1 < ed.pointCount; ++k)
                c.line(g.points[ed.firstPoint + k], g.points[ed.firstPoint + k + 1], w, col, 0.95f);
            if (details && (ed.flags & EdgeCars) && ppm > 1.5f) {
                // Ligne centrale (sens de circulation).
                for (uint32_t k = 0; k + 1 < ed.pointCount; ++k)
                    c.line(g.points[ed.firstPoint + k], g.points[ed.firstPoint + k + 1], 0.25f, {150, 150, 150}, 0.7f);
            }
        }
    if (details) {
        for (const Crosswalk& cw : g.crosswalks) {
            Vec2 d = cw.b - cw.a;
            Vec2 along = perpLeft(normalizeOr(d, {1, 0}));
            int stripes = int(length(d) / 0.9f);
            for (int s = 0; s <= stripes; s += 2) {
                Vec2 p = lerp(cw.a, cw.b, float(s) / float(stripes > 0 ? stripes : 1));
                c.line(p - along * 1.2f, p + along * 1.2f, 0.5f, {60, 60, 70});
            }
        }
        for (uint32_t n = 0; n < g.nodes.size(); ++n) {
            const NavNode& nd = g.nodes[n];
            if (nd.flags & NodeSignal) {
                c.disc(nd.pos, 3.f, {20, 20, 20});
                c.disc(nd.pos, 2.0f, {230, 40, 40});
            } else if (nd.flags & NodeJunction) {
                c.disc(nd.pos, 1.2f, {110, 110, 130});
            }
        }
    }
    if (pois)
        for (const Poi& p : g.pois) {
            Color col = poiColor(PoiType(p.type));
            c.line(p.pos, p.door, 0.3f, col, 0.5f);
            c.disc(p.pos, 1.8f, col);
        }
}

void legend(Canvas& c, int x, int y, const char* const* labels, const Color* colors, int n, int size) {
    int lineH = 7 * size + 4;
    int maxLen = 0;
    for (int i = 0; i < n; ++i) maxLen = maxLen > int(std::strlen(labels[i])) ? maxLen : int(std::strlen(labels[i]));
    c.rectPx(x - 6, y - 6, x + 4 * size * maxLen + 10 * size + 14, y + lineH * n + 2, {0, 0, 0}, 0.65f);
    for (int i = 0; i < n; ++i) {
        c.rectPx(x, y + i * lineH, x + 6 * size, y + i * lineH + 5 * size, colors[i]);
        c.text(x + 9 * size, y + i * lineH, labels[i], size, {235, 235, 235});
    }
}

} // namespace mai
