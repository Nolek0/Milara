// Image de l'étape 8 : police (recherche, barrages) et fusillade (couvertures, tours de tir).
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>
#include <vector>

namespace mai {

namespace {
void carBox(Canvas& c, Vec2 pos, float heading, Color col) {
    Vec2 f = dirOf(heading), r = rightOf(f);
    c.polygon({pos + f * 2.25f + r * 0.92f, pos + f * 2.25f - r * 0.92f, pos - f * 2.25f - r * 0.92f, pos - f * 2.25f + r * 0.92f}, col);
}
} // namespace

int demoStep8(const std::string& root, const std::string& out) {
    const int panel = 760;
    Canvas big(panel * 2 + 30, 0, 0, float(panel * 2 + 30), float(panel + 120), {15, 15, 20});
    big.text(16, 14, "ETAPE 8 - POLICE ET CLANS", 4, {255, 255, 255});
    // ---- 1) Recherche : 3 étoiles, Luca a disparu ----
    {
        SimHarness h;
        h.init(root, {578, -446}, 380.f, 808);
        h.clock.setTime(0, 15.0);
        h.populate(40, 30);
        uint32_t e = h.graph->nearestDriveEdge(h.center, 80.f);
        Vec2 a = h.graph->pointAt(e, h.graph->edges[e].length * 0.5f);
        PlayerState& pl = h.world->playerMut();
        pl.position = lift(a);
        h.ai.setWantedLevel(3);
        std::vector<std::vector<Vec2>> trails(h.ai.cars().size());
        for (int f = 0; f < 4 * 30; ++f) h.step(1.f / 30.f);
        // Luca s'enfuit à pied vers le nord-est, hors de vue.
        Vec2 hide = a + Vec2(70, -60);
        for (int f = 0; f < 35 * 30; ++f) {
            float t = minf(1.f, float(f) / (20.f * 30.f));
            pl.position = lift(lerp(a, hide, t));
            h.step(1.f / 30.f);
            if (f % 10 == 0)
                for (size_t k = 0; k < h.ai.cars().size(); ++k)
                    if (h.ai.cars()[k].active && h.ai.cars()[k].police) trails[k].push_back(h.ai.cars()[k].pos);
        }
        const WantedState& w = h.ai.wanted();
        float half = 190;
        Canvas c(panel, w.lkp.x - half, w.lkp.z - half, w.lkp.x + half, w.lkp.z + half, {236, 232, 224});
        for (const auto& b : h.world->map().buildings) c.polygon(b.outline, {205, 196, 184});
        drawGraph(c, *h.graph, false, false);
        c.disc(w.lkp, w.searchRadius, {255, 60, 60}, 0.12f);
        c.ring(w.lkp, w.searchRadius, 3, {230, 40, 40});
        c.text(int(c.px(w.lkp.x)) - 40, int(c.py(w.lkp.z)) - 30, "DERNIERE POSITION", 2, {150, 0, 0});
        c.disc(w.lkp, 2.5f, {150, 0, 0});
        for (size_t k = 0; k < trails.size(); ++k)
            for (size_t q = 1; q < trails[k].size(); ++q) c.line(trails[k][q - 1], trails[k][q], 2.f, {40, 90, 230}, 0.7f);
        for (const CarAgent& car : h.ai.cars()) {
            if (!car.active) continue;
            carBox(c, car.pos, car.heading, car.police ? (car.roadblock ? Color{255, 200, 0} : Color{30, 70, 220}) : Color{150, 150, 160});
        }
        for (const PedAgent& p : h.ai.peds()) {
            if (!p.active) continue;
            if (p.combat.role == CombatRole::Cop && p.carSeat < 0) { c.disc(p.pos, 2.2f, {0, 0, 0}); c.disc(p.pos, 1.6f, {30, 70, 220}); }
        }
        for (const Roadblock& r : h.ai.roadblocks()) if (r.active) c.ring(r.pos, 9.f, 3, {255, 170, 0});
        c.disc(flat(pl.position), 3.f, {0, 0, 0});
        c.ring(flat(pl.position), 5.f, 3, {0, 0, 0});
        c.text(int(c.px(pl.position.x)) + 12, int(c.py(pl.position.z)) - 6, "LUCA (CACHE)", 2, {0, 0, 0});
        c.rectPx(0, 0, c.width(), 40, {0, 0, 0}, 0.65f);
        char buf[160];
        std::snprintf(buf, sizeof buf, "1. %d ETOILES : LUCA A DISPARU DEPUIS %.0f S", w.level, h.ai.time() - w.lastSeen);
        c.text(12, 10, buf, 3, {255, 255, 255});
        c.rectPx(0, c.height() - 60, c.width(), c.height(), {0, 0, 0}, 0.6f);
        c.text(12, c.height() - 52, "ROUGE : ZONE DE RECHERCHE (ELLE GRANDIT). BLEU : POLICE ET SES TRAJETS.", 2, {255, 255, 255});
        c.text(12, c.height() - 30, "JAUNE : BARRAGES SUR LES ROUTES DE SORTIE. LES AGENTS FOUILLENT A PIED.", 2, {255, 255, 255});
        big.blit(c, 10, 70);
    }
    // ---- 2) Fusillade avec une bande ----
    {
        SimHarness h;
        h.init(root, {578, -446}, 380.f, 5);
        h.clock.setTime(0, 15.0);
        const NavGraph& g = *h.graph;
        int best = -1;
        Vec2 spot = h.center;
        for (uint32_t n = 0; n < g.nodes.size(); ++n) {
            const NavNode& nd = g.nodes[n];
            if (nd.carLinks < 4 || dist(nd.pos, h.center) > 350) continue;
            int count = 0;
            for (const CoverPoint& cp : g.covers) count += distSq(cp.pos, nd.pos) < 900.f;
            if (count > best) { best = count; spot = nd.pos; }
        }
        PlayerState& pl = h.world->playerMut();
        pl.position = lift(spot);
        pl.weaponDrawn = true;
        h.ai.setRelation(Faction::Varrone, Faction::Player, -1.f);
        int sq = h.ai.createSquad(Faction::Varrone);
        for (int k = 0; k < 5; ++k) {
            Vec2 at = spot + dirOf(0.4f + float(k) * 0.25f) * 22.f;
            float along;
            uint32_t e = g.nearestEdge(at, 30.f, EdgePeds, &along);
            int gg = h.ai.spawnCombatant(g.pointAt(e, along), Faction::Varrone, CombatRole::Gangster, WeaponClass::Pistol, sq);
            h.ai.pedsMut()[size_t(gg)].mind.playerAwareness = 1.f;
            h.ai.pedsMut()[size_t(gg)].heading = headingOf(spot - at);
        }
        for (int k = 0; k < 4; ++k) {
            float along;
            uint32_t e = g.nearestEdge(spot + dirOf(0.3f + float(k) * 0.4f) * 15.f, 30.f, EdgeCars, &along);
            int car = h.ai.spawnCar(e, along, true, 0);
            if (car >= 0) h.ai.carsMut()[size_t(car)].parked = true;
        }
        std::vector<std::vector<Vec2>> trails(h.ai.peds().size());
        struct Shot { Vec2 a, b; bool hit; };
        std::vector<Shot> shots;
        for (int f = 0; f < 14 * 30; ++f) {
            h.step(1.f / 30.f, false);
            if (f % 6 == 0)
                for (size_t k = 0; k < h.ai.peds().size(); ++k) if (h.ai.peds()[k].active) trails[k].push_back(h.ai.peds()[k].pos);
            GameEvent ev[64];
            int n = h.ai.drainOutgoing(ev, 64);
            for (int q = 0; q < n; ++q)
                if (ev[q].type == EventType::Gunshot && ev[q].target == kPlayerId && f > 9 * 30)
                    shots.push_back({flat(ev[q].position), spot + Vec2(h.ai.rng().range(-1.f, 1.f), h.ai.rng().range(-1.f, 1.f)) * (ev[q].custom ? 0.3f : 1.5f), ev[q].custom != 0});
        }
        float half = 30;
        Canvas c(panel, spot.x - half, spot.z - half, spot.x + half, spot.z + half, {236, 232, 224});
        for (const auto& b : h.world->map().buildings) c.polygon(b.outline, {205, 196, 184});
        drawGraph(c, g, true, false);
        for (const CoverPoint& cp : g.covers)
            if (distSq(cp.pos, spot) < 40.f * 40.f) { c.disc(cp.pos, 0.35f, {0, 150, 80}); c.line(cp.pos, cp.pos + cp.normal * 0.9f, 0.12f, {0, 150, 80}); }
        for (const CarAgent& car : h.ai.cars()) if (car.active) carBox(c, car.pos, car.heading, {130, 130, 140});
        for (const Shot& s : shots) c.line(s.a, s.b, 0.08f, s.hit ? Color{230, 0, 0} : Color{120, 120, 120}, 0.6f);
        for (size_t k = 0; k < trails.size(); ++k)
            for (size_t q = 1; q < trails[k].size(); ++q) c.line(trails[k][q - 1], trails[k][q], 0.15f, {200, 90, 0}, 0.8f);
        for (const PedAgent& p : h.ai.peds()) {
            if (!p.active) continue;
            Color col = p.combat.token ? Color{255, 0, 0} : p.combat.inCover ? Color{200, 90, 0} : Color{255, 160, 60};
            c.disc(p.pos, 0.55f, {0, 0, 0});
            c.disc(p.pos, 0.42f, col);
            c.arrow(p.pos, dirOf(p.heading), 1.f, 2.f, {0, 0, 0});
        }
        c.disc(spot, 0.6f, {0, 0, 0});
        c.ring(spot, 1.0f, 3, {0, 0, 0});
        c.text(int(c.px(spot.x)) + 16, int(c.py(spot.z)) - 6, "LUCA", 2, {0, 0, 0});
        const auto& st = h.ai.stats;
        c.rectPx(0, 0, c.width(), 40, {0, 0, 0}, 0.65f);
        c.text(12, 10, "2. FUSILLADE AVEC UNE BANDE (14 S)", 3, {255, 255, 255});
        char buf[200];
        c.rectPx(0, c.height() - 82, c.width(), c.height(), {0, 0, 0}, 0.6f);
        c.text(12, c.height() - 74, "VERT : COUVERTURES (COINS DE MURS). GRIS : VOITURES GAREES (AUSSI DES ABRIS).", 2, {255, 255, 255});
        c.text(12, c.height() - 52, "ROUGE VIF : CELUI QUI A LE DROIT DE TIRER (2 MAX). ORANGE : A COUVERT, ATTEND.", 2, {255, 255, 255});
        std::snprintf(buf, sizeof buf, "TIRS VERS LUCA : %llu, TOUCHES %llu (TRAITS ROUGES). TRAJETS EN ORANGE.", (unsigned long long)st.shotsAtPlayer,
                      (unsigned long long)st.hitsOnPlayer);
        c.text(12, c.height() - 30, buf, 2, {255, 255, 255});
        big.blit(c, 20 + panel, 70);
    }
    big.savePng(out + "/etape-8.png");
    std::printf("image : %s/etape-8.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(8, mai::demoStep8);
