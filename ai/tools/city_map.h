// Milara — lecture de data/ville.json pour les outils de l'IA (graphe, démos, tests).
// Convertit dans le repère du jeu : X = x, Z = -y.
#pragma once
#include "milara_ai/math.h"
#include <string>
#include <vector>

namespace mai {

struct MapPolyline {
    std::vector<Vec2> pts;
    std::string kind;   // residential, secondary, pedestrian, highway, ramp, canal...
    float width = 0;
    int level = 0;      // 1 pont, -1 tunnel (rues) ; hauteurs pour autoroutes
    float heightFrom = 0, heightTo = 0;
    std::string name;
};

struct MapPolygon {
    std::vector<Vec2> outline;
    std::vector<std::vector<Vec2>> holes;
    float height = 0;
    bool landmark = false;
};

struct CityMap {
    std::vector<MapPolygon> buildings, waters, parks;
    std::vector<MapPolyline> roads, highways, ramps, canals, rails, quays;
    MapPolygon island, breakwater;
    Vec2 minCorner{1e9f, 1e9f}, maxCorner{-1e9f, -1e9f};

    bool load(const std::string& path, std::string* error);
};

} // namespace mai
