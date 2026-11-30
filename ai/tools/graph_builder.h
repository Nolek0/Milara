// Milara — construction hors ligne du graphe de l'IA à partir de data/ville.json.
#pragma once
#include "city_map.h"
#include "milara_ai/json.h"
#include "milara_ai/nav_graph.h"
#include <string>
#include <vector>

namespace mai {

struct GraphReport {
    int lines = 0, sharedVertices = 0, endpointSnaps = 0, crossings = 0, rampLinks = 0, rampMisses = 0;
    int gapBridges = 0, dualCarriageway = 0, oneWayTraps = 0, covers = 0;
    int carComponents = 0, pedComponents = 0;
    float carMainShare = 0, pedMainShare = 0;   // part des routes dans la plus grande composante
    int isolatedCarEdges = 0, isolatedPedEdges = 0;
    std::vector<Vec2> isolatedSpots;             // un point par morceau isolé (pour l'image)
    std::vector<std::string> warnings;
    int poiCount[int(PoiType::Count)] = {};
};

bool buildNavGraph(const CityMap& map, const Json& rules, NavGraph& out, GraphReport& report);
std::string reportText(const NavGraph& g, const GraphReport& r);

} // namespace mai
