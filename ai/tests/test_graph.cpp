#include "test.h"
#include "city_map.h"
#include "graph_builder.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace mai;

namespace {
struct Built {
    CityMap map;
    NavGraph g;
    GraphReport rep;
    bool ok = false;
};
const Built& built() {
    static Built b;
    static bool done = false;
    if (!done) {
        done = true;
        std::string err;
        if (!b.map.load(mai_test::repoRoot() + "/data/ville.json", &err)) { std::printf("  %s\n", err.c_str()); return b; }
        Json rules = Json::loadFile(mai_test::repoRoot() + "/assets/ai/graphe_regles.json", &err);
        if (!err.empty()) { std::printf("  %s\n", err.c_str()); return b; }
        b.ok = buildNavGraph(b.map, rules, b.g, b.rep);
    }
    return b;
}
} // namespace

TEST(graphe_construit) {
    const Built& b = built();
    CHECK(b.ok);
    const NavGraph& g = b.g;
    CHECK(g.nodes.size() > 5000);
    CHECK(g.edges.size() > 8000);
    CHECK(g.signals.size() > 200);
    CHECK(g.crosswalks.size() > 1500);
    CHECK(b.rep.rampMisses == 0);
    CHECK_MSG(b.rep.carMainShare > 0.98f, "voitures %.3f", b.rep.carMainShare);
    CHECK_MSG(b.rep.pedMainShare > 0.94f, "pietons %.3f", b.rep.pedMainShare);
    // Chaque type de lieu utile existe.
    for (PoiType t : {PoiType::Home, PoiType::Shop, PoiType::Cafe, PoiType::Restaurant, PoiType::Bar, PoiType::Office,
                      PoiType::Warehouse, PoiType::Park, PoiType::Bench, PoiType::BusStop, PoiType::Parking, PoiType::Square})
        CHECK_MSG(b.rep.poiCount[int(t)] > 0, "%s", poiTypeName(t));
    CHECK(g.memoryBytes() < 8u * 1024 * 1024);
}

TEST(graphe_coherent) {
    const NavGraph& g = built().g;
    int bad = 0, tooLong = 0, zero = 0;
    for (uint32_t n = 0; n < g.nodes.size(); ++n) {
        const NavLink* l = g.linksOf(n);
        for (int k = 0; k < g.nodes[n].linkCount; ++k) {
            const NavEdge& e = g.edges[l[k].edge];
            bool fw = l[k].forward != 0;
            if ((fw ? e.a : e.b) != n || (fw ? e.b : e.a) != l[k].other) ++bad;
        }
        if (g.sectorOf(g.nodes[n].pos) != g.nodes[n].sector) ++bad;
    }
    for (uint32_t e = 0; e < g.edges.size(); ++e) {
        const NavEdge& ed = g.edges[e];
        if (ed.length > 61.f) ++tooLong;
        if (ed.length < 0.05f || ed.a == ed.b) ++zero;
        // Le tracé commence et finit sur les nœuds.
        if (dist(g.points[ed.firstPoint], g.nodes[ed.a].pos) > 0.01f) ++bad;
        if (dist(g.points[ed.firstPoint + ed.pointCount - 1], g.nodes[ed.b].pos) > 0.01f) ++bad;
    }
    CHECK_MSG(bad == 0, "%d incoherences", bad);
    CHECK_MSG(tooLong == 0, "%d troncons trop longs", tooLong);
    CHECK_MSG(zero == 0, "%d troncons vides", zero);
}

// Aucun tronçon isolé caché : tout ce qui n'est pas dans le grand réseau (où l'on peut aller ET
// revenir, sens uniques compris) est marqué « isolé », et rien d'autre.
TEST(graphe_aucun_isole_cache) {
    const NavGraph& g = built().g;
    uint32_t start = NavGraph::kNone;
    for (uint32_t e = 0; e < g.edges.size() && start == NavGraph::kNone; ++e)
        if ((g.edges[e].flags & EdgeCars) && !(g.edges[e].flags & EdgeIsolated)) start = e;
    CHECK(start != NavGraph::kNone);
    auto reach = [&](bool backward) {
        std::vector<uint8_t> seen(g.nodes.size(), 0);
        std::vector<uint32_t> st{g.edges[start].a};
        seen[g.edges[start].a] = 1;
        while (!st.empty()) {
            uint32_t n = st.back();
            st.pop_back();
            const NavLink* l = g.linksOf(n);
            for (int k = 0; k < g.nodes[n].linkCount; ++k) {
                const NavEdge& e = g.edges[l[k].edge];
                if (!(e.flags & EdgeCars)) continue;
                bool ok = !(e.flags & EdgeOneWay) || (backward ? !l[k].forward : l[k].forward);
                if (ok && !seen[l[k].other]) { seen[l[k].other] = 1; st.push_back(l[k].other); }
            }
        }
        return seen;
    };
    std::vector<uint8_t> fw = reach(false), bw = reach(true);
    int hidden = 0, wrong = 0;
    for (uint32_t e = 0; e < g.edges.size(); ++e) {
        const NavEdge& ed = g.edges[e];
        if (!(ed.flags & EdgeCars)) continue;
        bool inMain = fw[ed.a] && bw[ed.a] && fw[ed.b] && bw[ed.b];
        bool isolated = ed.flags & EdgeIsolated;
        if (!inMain && !isolated) ++hidden;
        if (inMain && isolated) ++wrong;
    }
    CHECK_MSG(hidden == 0, "%d troncons isoles non marques", hidden);
    CHECK_MSG(wrong == 0, "%d troncons marques a tort", wrong);
}

TEST(graphe_fichier_a_jour) {
    const Built& b = built();
    std::string path = mai_test::outDir() + "/graphe_test.bin";
    CHECK(b.g.save(path));
    NavGraph g2;
    std::string err;
    CHECK_MSG(g2.load(path, &err), "%s", err.c_str());
    CHECK(g2.nodes.size() == b.g.nodes.size() && g2.edges.size() == b.g.edges.size() && g2.pois.size() == b.g.pois.size());
    // Le graphe livré dans assets/ai doit être celui qu'on reconstruit aujourd'hui.
    NavGraph shipped;
    CHECK_MSG(shipped.load(mai_test::repoRoot() + "/assets/ai/graphe.bin", &err), "%s", err.c_str());
    bool same = shipped.edges.size() == b.g.edges.size() && shipped.nodes.size() == b.g.nodes.size() &&
                shipped.pois.size() == b.g.pois.size() && shipped.crosswalks.size() == b.g.crosswalks.size();
    for (size_t i = 0; same && i < shipped.edges.size(); ++i)
        same = std::memcmp(&shipped.edges[i], &b.g.edges[i], sizeof(NavEdge)) == 0;
    CHECK_MSG(same, "assets/ai/graphe.bin est perime : relancer ai_graph");
}

TEST(graphe_requetes) {
    const NavGraph& g = built().g;
    // Route la plus proche : on retrouve la route d'où vient un point.
    int ok = 0, tries = 0;
    for (uint32_t e = 0; e < g.edges.size(); e += 37) {
        const NavEdge& ed = g.edges[e];
        Vec2 dir;
        Vec2 p = g.pointAt(e, ed.length * 0.5f, &dir);
        float along = 0, d = 0;
        uint32_t found = g.nearestEdge(p + perpLeft(dir) * 0.3f, 20.f, 0, &along, &d);
        ++tries;
        if (found != NavGraph::kNone && d < 0.5f) ++ok;
    }
    CHECK_MSG(ok == tries, "%d/%d", ok, tries);
    // Les bouts du tracé.
    const NavEdge& e0 = g.edges[10];
    CHECK(dist(g.pointAt(10, 0), g.nodes[e0.a].pos) < 0.01f);
    CHECK(dist(g.pointAt(10, e0.length), g.nodes[e0.b].pos) < 0.05f);
    // Les secteurs couvrent tous les nœuds.
    size_t total = 0;
    for (const Sector& s : g.sectors) total += s.nodeCount;
    CHECK(total == g.nodes.size());
    // Feux : deux groupes à chaque carrefour à feux.
    int twoGroups = 0;
    for (const Signal& s : g.signals) {
        const NavLink* l = g.linksOf(s.node);
        bool has0 = false, has1 = false;
        for (int k = 0; k < g.nodes[s.node].linkCount; ++k) (l[k].signalGroup ? has1 : has0) = true;
        twoGroups += has0 && has1;
    }
    CHECK_MSG(twoGroups > int(g.signals.size()) * 8 / 10, "%d/%zu", twoGroups, g.signals.size());
}
