// Image de l'étape 9 : poursuite, fuite, dégagement, sirène.
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>
#include <vector>

namespace mai {

namespace {
uint32_t pickStreet(const SimHarness& h, Vec2 near, float minLen, bool twoWay) {
    const NavGraph& g = *h.graph;
    uint32_t best = NavGraph::kNone;
    float bd = 1e9f;
    for (uint32_t e = 0; e < g.edges.size(); ++e) {
        const NavEdge& ed = g.edges[e];
        if (ed.pointCount != 2 || ed.length < minLen || !(ed.flags & EdgeCars) || (ed.flags & (EdgeIsolated | EdgeElevated | EdgeNoTraffic))) continue;
        if (twoWay && ((ed.flags & EdgeOneWay) || ed.lanesAB != 1 || ed.lanesBA != 1)) continue;
        float d = dist(g.nodes[ed.a].pos, near);
        if (d < bd) { bd = d; best = e; }
    }
    return best;
}
void box(Canvas& c, const CarAgent& car, Color col) {
    Vec2 f = dirOf(car.heading), r = rightOf(f);
    c.polygon({car.pos + f * 2.25f + r * 0.92f, car.pos + f * 2.25f - r * 0.92f, car.pos - f * 2.25f - r * 0.92f, car.pos - f * 2.25f + r * 0.92f}, col);
}
Canvas frame(SimHarness& h, Vec2 ctr, float half, const char* title, bool details) {
    Canvas c(760, ctr.x - half, ctr.z - half, ctr.x + half, ctr.z + half, {236, 232, 224});
    for (const auto& b : h.world->map().buildings) c.polygon(b.outline, {205, 196, 184});
    drawGraph(c, *h.graph, details, false);
    c.rectPx(0, 0, c.width(), 40, {0, 0, 0}, 0.65f);
    c.text(12, 10, title, 3, {255, 255, 255});
    return c;
}
void legendBar(Canvas& c, const char* l1) {
    c.rectPx(0, c.height() - 36, c.width(), c.height(), {0, 0, 0}, 0.6f);
    c.text(12, c.height() - 28, l1, 2, {255, 255, 255});
}
} // namespace

int demoStep9(const std::string& root, const std::string& out) {
    const int panel = 760;
    Canvas big(panel * 2 + 30, 0, 0, float(panel * 2 + 30), float(panel * 2 + 100), {15, 15, 20});
    big.text(16, 14, "ETAPE 9 - CONDUITE AVANCEE", 4, {255, 255, 255});
    // 1) Poursuite.
    {
        SimHarness h;
        h.init(root, {578, -446}, 500.f, 21);
        h.world->playerMut().position = lift(h.center + Vec2(800, 800));
        uint32_t e = pickStreet(h, h.center, 40, false);
        int target = h.ai.spawnCar(e, h.graph->edges[e].length * 0.6f, true, 0);
        h.ai.carGoTo(target, pickStreet(h, h.center + Vec2(500, 300), 30, false), 10.f, true);
        std::vector<Vec2> tt, ct;
        for (int f = 0; f < 6 * 30; ++f) { h.step(1.f / 30.f, false); if (f % 6 == 0) tt.push_back(h.ai.cars()[size_t(target)].pos); }
        int chaser = h.ai.spawnCar(e, 2.f, true, 0);
        h.ai.carChase(chaser, h.ai.cars()[size_t(target)].id, true);
        std::vector<uint8_t> freeMark;
        for (int f = 0; f < 40 * 30; ++f) {
            h.step(1.f / 30.f, false);
            if (f % 6 == 0) {
                tt.push_back(h.ai.cars()[size_t(target)].pos);
                ct.push_back(h.ai.cars()[size_t(chaser)].pos);
                freeMark.push_back(h.ai.cars()[size_t(chaser)].freeDrive);
            }
        }
        Vec2 lo = tt[0], hi = tt[0];
        for (Vec2 p : tt) { lo = {minf(lo.x, p.x), minf(lo.z, p.z)}; hi = {maxf(hi.x, p.x), maxf(hi.z, p.z)}; }
        for (Vec2 p : ct) { lo = {minf(lo.x, p.x), minf(lo.z, p.z)}; hi = {maxf(hi.x, p.x), maxf(hi.z, p.z)}; }
        Vec2 ctr = (lo + hi) * 0.5f;
        float half = maxf(maxf(hi.x - lo.x, hi.z - lo.z) * 0.55f, 60.f);
        Canvas c = frame(h, ctr, half, "1. POURSUITE", false);
        for (size_t k = 1; k < tt.size(); ++k) c.line(tt[k - 1], tt[k], 2.5f, {40, 110, 230});
        for (size_t k = 1; k < ct.size(); ++k) c.line(ct[k - 1], ct[k], 1.6f, freeMark[k] ? Color{255, 150, 0} : Color{220, 30, 30});
        box(c, h.ai.cars()[size_t(target)], {40, 110, 230});
        box(c, h.ai.cars()[size_t(chaser)], {220, 30, 30});
        legendBar(c, "BLEU : LA CIBLE. ROUGE : LE POURSUIVANT. ORANGE : CONDUITE LIBRE, IL LA PERCUTE");
        big.blit(c, 10, 70);
    }
    // 2) Fuite.
    {
        SimHarness h;
        h.init(root, {578, -446}, 500.f, 21);
        h.world->playerMut().position = lift(h.center + Vec2(800, 800));
        uint32_t e = pickStreet(h, h.center, 40, false);
        int runner = h.ai.spawnCar(e, h.graph->edges[e].length * 0.7f, true, 0);
        int chaser = h.ai.spawnCar(e, 3.f, true, 0);
        h.ai.setDriveStyle(chaser, "prudent");
        h.ai.carFlee(runner, h.ai.cars()[size_t(chaser)].id);
        float along;
        uint32_t te = h.graph->nearestDriveEdge(h.ai.cars()[size_t(runner)].pos, 30.f, &along);
        h.ai.carGoTo(chaser, te, along, true);
        std::vector<Vec2> rt, ct;
        for (int f = 0; f < 40 * 30; ++f) {
            h.step(1.f / 30.f, false);
            if (f % 6 == 0) { rt.push_back(h.ai.cars()[size_t(runner)].pos); ct.push_back(h.ai.cars()[size_t(chaser)].pos); }
        }
        Vec2 lo = rt[0], hi = rt[0];
        for (Vec2 p : rt) { lo = {minf(lo.x, p.x), minf(lo.z, p.z)}; hi = {maxf(hi.x, p.x), maxf(hi.z, p.z)}; }
        Vec2 ctr = (lo + hi) * 0.5f;
        float half = maxf(maxf(hi.x - lo.x, hi.z - lo.z) * 0.55f, 80.f);
        Canvas c = frame(h, ctr, half, "2. FUITE (STYLE : FUITE)", false);
        for (size_t k = 1; k < rt.size(); ++k) c.line(rt[k - 1], rt[k], 2.5f, {40, 170, 70});
        for (size_t k = 1; k < ct.size(); ++k) c.line(ct[k - 1], ct[k], 1.8f, {220, 30, 30});
        box(c, h.ai.cars()[size_t(runner)], {40, 170, 70});
        box(c, h.ai.cars()[size_t(chaser)], {220, 30, 30});
        char buf[120];
        std::snprintf(buf, sizeof buf, "VERT : LE FUYARD (GRILLE LES FEUX). ROUGE : POURSUIVANT. ECART FINAL %.0f M",
                      dist(h.ai.cars()[size_t(runner)].pos, h.ai.cars()[size_t(chaser)].pos));
        legendBar(c, buf);
        big.blit(c, 20 + panel, 70);
    }
    // 3) Dégagement.
    {
        SimHarness h;
        h.init(root, {578, -446}, 500.f, 21);
        h.world->playerMut().position = lift(h.center + Vec2(800, 800));
        uint32_t e = pickStreet(h, h.center, 45, true);
        float len = h.graph->edges[e].length;
        for (int k = 0; k < 2; ++k) {
            int b = h.ai.spawnCar(e, len * 0.7f, k == 0, 0);
            h.ai.carsMut()[size_t(b)].parked = true;
        }
        int c0 = h.ai.spawnCar(e, 6.f, true, 0);
        h.ai.carGoTo(c0, pickStreet(h, h.center + Vec2(300, -300), 30, false), 10.f, true);
        std::vector<Vec2> tr;
        for (int f = 0; f < 45 * 30; ++f) { h.step(1.f / 30.f, false); if (f % 4 == 0) tr.push_back(h.ai.cars()[size_t(c0)].pos); }
        Vec2 block = h.graph->pointAt(e, len * 0.7f);
        Canvas c = frame(h, block, 45, "3. RUE BARREE : IL SE DEGAGE", true);
        for (size_t k = 1; k < tr.size(); ++k) c.line(tr[k - 1], tr[k], 0.5f, {40, 110, 230});
        for (const CarAgent& car : h.ai.cars()) if (car.active) box(c, car, car.parked ? Color{150, 150, 150} : Color{40, 110, 230});
        legendBar(c, "GRIS : RUE BARREE. BLEU : MARCHE ARRIERE, DEMI-TOUR, AUTRE CHEMIN");
        big.blit(c, 10, 80 + panel);
    }
    // 4) Sirène.
    {
        SimHarness h;
        h.init(root, {578, -446}, 500.f, 21);
        h.world->playerMut().position = lift(h.center + Vec2(800, 800));
        uint32_t e = pickStreet(h, h.center, 50, false);
        int front = h.ai.spawnCar(e, 30.f, true, 0);
        h.ai.carGoTo(front, e, h.graph->edges[e].length - 2.f, true);
        h.ai.carsMut()[size_t(front)].style.speedFactor = 0.5f;
        int cop = h.ai.spawnCar(e, 3.f, true, 0);
        h.ai.carsMut()[size_t(cop)].police = true;
        h.ai.carsMut()[size_t(cop)].siren = true;
        h.ai.setDriveStyle(cop, "police");
        h.ai.carGoTo(cop, e, h.graph->edges[e].length - 2.f, true);
        std::vector<Vec2> ft, pt;
        for (int f = 0; f < 5 * 30; ++f) {
            h.step(1.f / 30.f, false);
            if (f % 3 == 0) { ft.push_back(h.ai.cars()[size_t(front)].pos); pt.push_back(h.ai.cars()[size_t(cop)].pos); }
        }
        Vec2 mid = h.graph->pointAt(e, h.graph->edges[e].length * 0.5f);
        Canvas c = frame(h, mid, 30, "4. SIRENE : IL SE RANGE", true);
        for (size_t k = 1; k < ft.size(); ++k) c.line(ft[k - 1], ft[k], 0.4f, {40, 170, 70});
        for (size_t k = 1; k < pt.size(); ++k) c.line(pt[k - 1], pt[k], 0.4f, {30, 60, 220});
        box(c, h.ai.cars()[size_t(front)], {40, 170, 70});
        box(c, h.ai.cars()[size_t(cop)], {30, 60, 220});
        legendBar(c, "BLEU : POLICE AVEC SIRENE. VERT : LA VOITURE SE SERRE A DROITE ET RALENTIT");
        big.blit(c, 20 + panel, 80 + panel);
    }
    big.savePng(out + "/etape-9.png");
    std::printf("image : %s/etape-9.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(9, mai::demoStep9);
