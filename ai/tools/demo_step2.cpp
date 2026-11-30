// Image de l'étape 2 : le graphe de la ville.
#include "canvas.h"
#include "city_map.h"
#include "demo_registry.h"
#include "demo_world.h"
#include "graph_builder.h"
#include "graph_draw.h"
#include <cstdio>

namespace mai {

int demoStep2(const std::string& root, const std::string& out) {
    CityMap map;
    std::string err;
    if (!map.load(root + "/data/ville.json", &err)) { std::printf("%s\n", err.c_str()); return 1; }
    NavGraph g;
    if (!g.load(root + "/assets/ai/graphe.bin", &err)) { std::printf("%s (lancer ai_graph)\n", err.c_str()); return 1; }
    DemoWorld world(&map);

    // Vue 1 : toute la ville, zones et morceaux isolés.
    {
        Vec2 lo = map.minCorner - Vec2(150, 150), hi = map.maxCorner + Vec2(150, 150);
        Canvas c(1600, lo.x, lo.z, hi.x, hi.z, {30, 34, 44});
        for (const auto& w : map.waters) c.polygon(w.outline, {40, 70, 110});
        for (const auto& k : map.canals) for (size_t i = 0; i + 1 < k.pts.size(); ++i) c.line(k.pts[i], k.pts[i + 1], 18, {40, 70, 110});
        // Teinte de zone sous les nœuds.
        const Color zc[4] = {{200, 170, 90}, {80, 160, 220}, {200, 90, 70}, {110, 190, 110}};
        for (const NavNode& n : g.nodes) c.disc(n.pos, 22, zc[n.zone], 0.10f);
        drawGraph(c, g, false, false);
        GraphReport dummy;
        for (const NavEdge& e : g.edges)
            if (e.flags & EdgeIsolated) c.ring(g.nodes[e.a].pos, 30, 3, {255, 0, 200});
        c.rectPx(0, 0, c.width(), 70, {0, 0, 0}, 0.6f);
        char buf[256];
        std::snprintf(buf, sizeof buf, "ETAPE 2 - GRAPHE DE MILARA : %zu CARREFOURS, %zu TRONCONS, %zu FEUX, %zu LIEUX",
                      g.nodes.size(), g.edges.size(), g.signals.size(), g.pois.size());
        c.text(14, 12, buf, 3, {255, 255, 255});
        c.text(14, 42, "ROSE ENTOURE: MORCEAU ISOLE (PAS DE TRAFIC). ORANGE: AUTOROUTES ET BRETELLES", 2, {220, 220, 220});
        const char* labels[] = {"CENTRO", "I CANALI", "PORTO VARRONE", "LE COLLINE"};
        legend(c, 20, c.height() - 130, labels, zc, 4, 3);
        c.savePng(out + "/etape-2-ville.png");
    }
    // Vue 2 : zoom sur Centro avec tous les détails.
    {
        Vec2 ctr(-60, -40);
        float half = 170;
        Canvas c(1600, ctr.x - half, ctr.z - half, ctr.x + half, ctr.z + half, {236, 232, 224});
        for (const auto& b : map.buildings) c.polygon(b.outline, {205, 196, 184});
        for (const auto& p : map.parks) c.polygon(p.outline, {190, 215, 170});
        drawGraph(c, g, true, true);
        c.rectPx(0, 0, c.width(), 60, {0, 0, 0}, 0.65f);
        c.text(14, 12, "ZOOM SUR CENTRO (340 M) : ROUTES, CARREFOURS, FEUX, PASSAGES PIETONS, LIEUX", 3, {255, 255, 255});
        const char* labels[] = {"FEU TRICOLORE", "CARREFOUR", "MAISON", "MAGASIN", "CAFE", "RESTAURANT", "BAR", "BUREAU",
                                "PARC / BANC", "PLACE", "ARRET DE BUS", "PARKING"};
        Color cols[] = {{230, 40, 40}, {110, 110, 130}, poiColor(PoiType::Home), poiColor(PoiType::Shop), poiColor(PoiType::Cafe),
                        poiColor(PoiType::Restaurant), poiColor(PoiType::Bar), poiColor(PoiType::Office), poiColor(PoiType::Park),
                        poiColor(PoiType::Square), poiColor(PoiType::BusStop), poiColor(PoiType::Parking)};
        legend(c, 20, c.height() - 12 * 18 - 20, labels, cols, 12, 2);
        c.savePng(out + "/etape-2-centro.png");
    }
    std::printf("images : %s/etape-2-ville.png et etape-2-centro.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(2, mai::demoStep2);
