// Milara — dessin du graphe de l'IA (images vues du dessus).
#pragma once
#include "canvas.h"
#include "milara_ai/nav_graph.h"

namespace mai {

Color poiColor(PoiType t);
Color roadColor(RoadKind k);
// Dessine les routes (couleur par type), et en option nœuds, feux, passages piétons, lieux.
void drawGraph(Canvas& c, const NavGraph& g, bool details, bool pois);
// Petit cadre de légende : carrés de couleur + texte.
void legend(Canvas& c, int x, int y, const char* const* labels, const Color* colors, int n, int size = 2);

} // namespace mai
