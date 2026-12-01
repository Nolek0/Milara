// Image de l'étape 7 : quatre réactions, vues du dessus avec leurs trajectoires.
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>
#include <vector>

namespace mai {

namespace {
uint32_t straightEdge(const SimHarness& h, Vec2 near, float minLen) {
    const NavGraph& g = *h.graph;
    uint32_t best = NavGraph::kNone;
    float bd = 1e9f;
    for (uint32_t e = 0; e < g.edges.size(); ++e) {
        const NavEdge& ed = g.edges[e];
        if (ed.pointCount != 2 || ed.length < minLen || RoadKind(ed.kind) != RoadKind::Residential) continue;
        if ((ed.flags & (EdgeOneWay | EdgeIsolated)) || ed.lanesAB != 1 || ed.lanesBA != 1) continue;
        float d = dist(g.nodes[ed.a].pos, near);
        if (d < bd) { bd = d; best = e; }
    }
    return best;
}
void drawCarBox(Canvas& c, const CarAgent& car, Color col) {
    Vec2 f = dirOf(car.heading), r = rightOf(f);
    c.polygon({car.pos + f * 2.25f + r * 0.92f, car.pos + f * 2.25f - r * 0.92f, car.pos - f * 2.25f - r * 0.92f, car.pos - f * 2.25f + r * 0.92f}, col);
    c.polygon({car.pos + f * 1.3f + r * 0.75f, car.pos + f * 1.3f - r * 0.75f, car.pos + f * 0.4f - r * 0.75f, car.pos + f * 0.4f + r * 0.75f}, {30, 40, 60});
}
Canvas frame(SimHarness& h, Vec2 ctr, float half, const char* title) {
    Canvas c(760, ctr.x - half, ctr.z - half, ctr.x + half, ctr.z + half, {236, 232, 224});
    const CityMap* map = SimHarness::sharedMap(".");
    (void)map;
    for (const auto& b : h.world->map().buildings) c.polygon(b.outline, {205, 196, 184});
    drawGraph(c, *h.graph, true, false);
    c.rectPx(0, 0, c.width(), 40, {0, 0, 0}, 0.65f);
    c.text(12, 10, title, 3, {255, 255, 255});
    return c;
}
} // namespace

int demoStep7(const std::string& root, const std::string& out) {
    const int panel = 760;
    Canvas big(panel * 2 + 30, 0, 0, float(panel * 2 + 30), float(panel * 2 + 120), {15, 15, 20});
    big.text(16, 14, "ETAPE 7 - REACTIONS", 4, {255, 255, 255});
    big.text(16, 54, "TRAITS = TRAJECTOIRES DES DERNIERES SECONDES. NOIR = LUCA.", 2, {210, 210, 210});
    char buf[160];

    // 1) Klaxon puis dépassement d'une voiture en double file.
    {
        SimHarness h;
        h.init(root, {578, -446}, 380.f, 7);
        uint32_t e = straightEdge(h, h.center, 55.f);
        int parked = h.ai.spawnCar(e, 28.f, true, 0);
        h.ai.carsMut()[size_t(parked)].parked = true;
        int c = h.ai.spawnCar(e, 4.f, true, 0);
        h.ai.carsMut()[size_t(c)].style.hornPatience = 2.f;
        EntityId id = h.ai.cars()[size_t(c)].id;
        h.ai.carGoTo(c, e, h.graph->edges[e].length - 4.f, true);
        h.world->playerMut().position = lift(h.center + Vec2(600, 600));
        std::vector<Vec2> trail, horns;
        for (int f = 0; f < 22 * 30; ++f) {
            h.step(1.f / 30.f, false);
            int ci = h.ai.findCar(id);
            if (ci < 0) break;
            const CarAgent& cc = h.ai.cars()[size_t(ci)];
            if (f % 5 == 0) trail.push_back(cc.pos);
            if (cc.horn && (horns.empty() || dist(horns.back(), cc.pos) > 0.5f)) horns.push_back(cc.pos);
        }
        Vec2 mid = h.graph->pointAt(e, h.graph->edges[e].length * 0.5f);
        Canvas cv = frame(h, mid, 32, "1. BLOQUE : KLAXON, PUIS IL DOUBLE");
        for (size_t k = 1; k < trail.size(); ++k) cv.line(trail[k - 1], trail[k], 0.35f, {40, 120, 230});
        for (Vec2 hp : horns) cv.ring(hp, 2.5f, 2, {255, 150, 0});
        for (const CarAgent& car : h.ai.cars()) if (car.active) drawCarBox(cv, car, car.parked ? Color{150, 150, 150} : Color{40, 120, 230});
        cv.text(12, cv.height() - 30, "GRIS : VOITURE EN DOUBLE FILE. ORANGE : COUPS DE KLAXON", 2, {40, 40, 40});
        big.blit(cv, 10, 90);
    }
    // 2) Accrochage : le conducteur sort et vient vers Luca.
    {
        SimHarness h;
        h.init(root, {578, -446}, 380.f, 8);
        uint32_t e = straightEdge(h, h.center + Vec2(150, 0), 55.f);
        int c = h.ai.spawnCar(e, 6.f, true, 0);
        CarAgent& car = h.ai.carsMut()[size_t(c)];
        car.driverPers.aggression = 0.95f;
        car.driverPers.bravery = 0.9f;
        EntityId id = car.id;
        h.ai.carGoTo(c, e, h.graph->edges[e].length - 4.f, true);
        PlayerState& pl = h.world->playerMut();
        pl.position = lift(h.center + Vec2(600, 600));
        for (int f = 0; f < 60; ++f) h.step(1.f / 30.f, false);
        const CarAgent* cc = &h.ai.cars()[size_t(h.ai.findCar(id))];
        pl.position = lift(cc->pos - dirOf(cc->heading) * 4.8f);
        pl.heading = cc->heading;
        pl.inVehicle = true;
        GameEvent hit;
        hit.type = EventType::VehicleHit;
        hit.source = kPlayerId;
        hit.target = id;
        hit.position = lift(cc->pos);
        hit.strength = 0.4f;
        h.ai.pushEvent(hit);
        std::vector<Vec2> trail;
        Action last = Action::Routine;
        for (int f = 0; f < 6 * 30; ++f) {
            h.step(1.f / 30.f, false);
            for (const PedAgent& p : h.ai.peds()) if (p.active) { if (f % 3 == 0) trail.push_back(p.pos); last = p.action; }
        }
        Canvas cv = frame(h, flat(pl.position), 14, "2. ACCROCHAGE : LE CONDUCTEUR SORT");
        for (const CarAgent& car2 : h.ai.cars()) if (car2.active) drawCarBox(cv, car2, {150, 150, 150});
        CarAgent fake;
        fake.pos = flat(pl.position);
        fake.heading = pl.heading;
        drawCarBox(cv, fake, {20, 20, 20});
        for (size_t k = 1; k < trail.size(); ++k) cv.line(trail[k - 1], trail[k], 0.15f, {230, 40, 40});
        for (const PedAgent& p : h.ai.peds()) if (p.active) { cv.disc(p.pos, 0.45f, {230, 40, 40}); cv.arrow(p.pos, dirOf(p.heading), 0.8f, 3, {0, 0, 0}); }
        std::snprintf(buf, sizeof buf, "NOIR : LUCA. ROUGE : LE CONDUCTEUR (%s)", last == Action::Fight ? "IL SE BAT" : last == Action::Insult ? "IL INSULTE" : actionName(last));
        cv.text(12, cv.height() - 30, buf, 2, {40, 40, 40});
        big.blit(cv, 20 + panel, 90);
    }
    // 3) Luca fonce en voiture : les piétons plongent sur le côté.
    {
        SimHarness h;
        h.init(root, {578, -446}, 380.f, 9);
        uint32_t e = straightEdge(h, h.center + Vec2(-150, 50), 50.f);
        Vec2 dir;
        Vec2 spot = h.graph->pointAt(e, h.graph->edges[e].length * 0.65f, &dir);
        std::vector<int> ped;
        for (int k = 0; k < 4; ++k) {
            int p = h.ai.spawnPed(spot + dir * (float(k) * 3.f) + rightOf(dir) * (float(k % 2) - 0.5f));
            h.ai.pedsMut()[size_t(p)].heading = headingOf(-dir);
            h.ai.forceAction(p, Action::Idle);
            ped.push_back(p);
        }
        PlayerState& pl = h.world->playerMut();
        pl.inVehicle = true;
        Vec2 start = spot - dir * 30.f;
        pl.velocity = dir * 13.f;
        std::vector<std::vector<Vec2>> trails(ped.size());
        std::vector<Vec2> car;
        for (int f = 0; f < 4 * 30; ++f) {
            pl.position = lift(start + dir * (13.f * float(f) / 30.f));
            pl.heading = headingOf(dir);
            h.step(1.f / 30.f, false);
            car.push_back(flat(pl.position));
            for (size_t k = 0; k < ped.size(); ++k) trails[k].push_back(h.ai.peds()[size_t(ped[k])].pos);
        }
        Canvas cv = frame(h, spot + dir * 4.f, 22, "3. LUCA FONCE : ILS PLONGENT");
        for (size_t k = 1; k < car.size(); ++k) cv.line(car[k - 1], car[k], 1.8f, {20, 20, 20}, 0.35f);
        for (auto& t : trails) {
            for (size_t k = 1; k < t.size(); ++k) cv.line(t[k - 1], t[k], 0.2f, {230, 40, 200});
            cv.disc(t.front(), 0.35f, {150, 150, 150});
            cv.disc(t.back(), 0.45f, {230, 40, 200});
        }
        std::snprintf(buf, sizeof buf, "NOIR : PASSAGE DE LUCA (47 KM/H). ROSE : PIETONS QUI PLONGENT");
        cv.text(12, cv.height() - 30, buf, 2, {40, 40, 40});
        big.blit(cv, 10, 100 + panel);
    }
    // 4) Coups de feu au milieu de la circulation.
    {
        SimHarness h;
        h.init(root, {578, -446}, 140.f, 31);
        h.populate(30, 22);
        for (int f = 0; f < 10 * 30; ++f) h.step(1.f / 30.f);
        PlayerState& pl = h.world->playerMut();
        uint32_t e = h.graph->nearestEdge(h.center, 40.f, EdgeCars);
        pl.position = lift(h.graph->pointAt(e, h.graph->edges[e].length * 0.5f) + Vec2(0, 0));
        pl.weaponDrawn = true;
        std::vector<std::vector<Vec2>> trails(h.ai.cars().size());
        for (int k = 0; k < 4; ++k) {
            GameEvent shot;
            shot.type = EventType::Gunshot;
            shot.source = kPlayerId;
            shot.position = pl.position;
            h.ai.pushEvent(shot);
            for (int f = 0; f < 12; ++f) h.step(1.f / 30.f);
        }
        for (int f = 0; f < 8 * 30; ++f) {
            h.step(1.f / 30.f);
            if (f % 6 == 0)
                for (size_t k = 0; k < h.ai.cars().size(); ++k)
                    if (h.ai.cars()[k].active) trails[k].push_back(h.ai.cars()[k].pos);
        }
        Canvas cv = frame(h, flat(pl.position), 70, "4. COUPS DE FEU DANS LA RUE");
        for (size_t k = 0; k < trails.size(); ++k) {
            const CarAgent& car = h.ai.cars()[k];
            Color col = car.panicking ? Color{230, 40, 40} : car.parked ? Color{150, 150, 150} : Color{40, 120, 230};
            for (size_t q = 1; q < trails[k].size(); ++q) cv.line(trails[k][q - 1], trails[k][q], 0.6f, col, 0.7f);
            if (car.active) drawCarBox(cv, car, col);
        }
        for (const PedAgent& p : h.ai.peds()) if (p.active) cv.disc(p.pos, 0.9f, p.action == Action::Flee ? Color{255, 120, 0} : p.action == Action::Hide || p.action == Action::Cower ? Color{170, 40, 200} : Color{120, 120, 130});
        cv.disc(flat(pl.position), 1.5f, {255, 255, 255});
        cv.ring(flat(pl.position), 2.5f, 3, {0, 0, 0});
        std::snprintf(buf, sizeof buf, "ROUGE : FUIT EN VOITURE. GRIS : ABANDONNEE (%llu). ORANGE : PIETONS QUI FUIENT",
                      (unsigned long long)h.ai.stats.carsAbandoned);
        cv.text(12, cv.height() - 30, buf, 2, {40, 40, 40});
        big.blit(cv, 20 + panel, 100 + panel);
    }
    big.savePng(out + "/etape-7.png");
    std::printf("image : %s/etape-7.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(7, mai::demoStep7);
