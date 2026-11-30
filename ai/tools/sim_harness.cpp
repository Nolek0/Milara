#include "sim_harness.h"
#include "milara_ai/json.h"
#include <chrono>
#include <cmath>
#include <cstdio>

namespace mai {

const CityMap* SimHarness::sharedMap(const std::string& root) {
    static CityMap m;
    static bool ok = false, tried = false;
    if (!tried) {
        tried = true;
        std::string err;
        ok = m.load(root + "/data/ville.json", &err);
        if (!ok) std::printf("carte : %s\n", err.c_str());
    }
    return ok ? &m : nullptr;
}

const NavGraph* SimHarness::sharedGraph(const std::string& root) {
    static NavGraph g;
    static bool ok = false, tried = false;
    if (!tried) {
        tried = true;
        std::string err;
        ok = g.load(root + "/assets/ai/graphe.bin", &err);
        if (!ok) std::printf("graphe : %s\n", err.c_str());
    }
    return ok ? &g : nullptr;
}

SimHarness::~SimHarness() { delete world; }

bool SimHarness::init(const std::string& root, Vec2 c, float r, uint64_t seed, int maxPeds, int maxCars) {
    const CityMap* map = sharedMap(root);
    graph = sharedGraph(root);
    if (!map || !graph) return false;
    world = new DemoWorld(map);
    world->setClock(&clock);
    center = c;
    radius = r;
    rng.reseed(seed, 3);
    AiConfig cfg;
    cfg.maxPeds = maxPeds;
    cfg.maxCars = maxCars;
    cfg.seed = seed;
    std::string err;
    Json pj = Json::loadFile(root + "/assets/ai/perception.json", &err);
    loadPerceptionSettings(pj, cfg.perception);
    Json dj = Json::loadFile(root + "/assets/ai/decisions.json", &err);
    std::string warn;
    cfg.decisionsLoaded = loadDecisionSettings(dj, cfg.decisions, &warn);
    if (!warn.empty()) std::printf("decisions.json : %s", warn.c_str());
    Json cj = Json::loadFile(root + "/assets/ai/combat.json", &err);
    Json polj = Json::loadFile(root + "/assets/ai/police.json", &err);
    warn.clear();
    loadCombatSettings(cj, polj, cfg.combat, &warn);
    loadDrivingSettings(Json::loadFile(root + "/assets/ai/conduite.json", &err), cfg.driving);
    if (!warn.empty()) std::printf("combat.json : %s", warn.c_str());
    ai.init(graph, world, cfg);
    world->playerMut().position = lift(c);
    carEdges.clear();
    pedPois.clear();
    for (uint32_t e = 0; e < graph->edges.size(); ++e) {
        const NavEdge& ed = graph->edges[e];
        if (!(ed.flags & EdgeCars) || (ed.flags & (EdgeIsolated | EdgeNoTraffic | EdgeElevated))) continue;
        if (ed.length < 12.f) continue;
        if (dist(graph->nodes[ed.a].pos, c) < r) carEdges.push_back(e);
    }
    for (uint32_t i = 0; i < graph->pois.size(); ++i) {
        const Poi& p = graph->pois[i];
        if (dist(p.door, c) > r) continue;
        if (graph->edges[p.edge].component != 0 && !(graph->edges[p.edge].flags & EdgeCars)) continue;
        if (graph->edges[p.edge].flags & EdgeIsolated) continue;
        pedPois.push_back(i);
    }
    return !carEdges.empty() && !pedPois.empty();
}

void SimHarness::giveCarDestination(int i) {
    uint32_t e = carEdges[rng.below(uint32_t(carEdges.size()))];
    ai.carGoTo(i, e, graph->edges[e].length * rng.range(0.3f, 0.7f));
}

void SimHarness::givePedDestination(int i) {
    const Poi& p = graph->pois[pedPois[rng.below(uint32_t(pedPois.size()))]];
    ai.pedGoTo(i, p.door);
}

void SimHarness::populate(int nPeds, int nCars) {
    for (int k = 0; k < nPeds; ++k) {
        const Poi& p = graph->pois[pedPois[rng.below(uint32_t(pedPois.size()))]];
        int i = ai.spawnPed(p.door + Vec2(rng.range(-0.5f, 0.5f), rng.range(-0.5f, 0.5f)), rng.range(1.15f, 1.55f));
        if (i >= 0) givePedDestination(i);
    }
    int placed = 0;
    for (int tries = 0; placed < nCars && tries < nCars * 40; ++tries) {
        uint32_t e = carEdges[rng.below(uint32_t(carEdges.size()))];
        const NavEdge& ed = graph->edges[e];
        float along = ed.length * rng.range(0.3f, 0.7f);
        bool fw = rng.chance(0.5f);
        if (ed.flags & EdgeOneWay) fw = true;
        Vec2 p = graph->pointAt(e, along);
        bool free = true;
        for (const CarAgent& c : ai.cars())
            if (c.active && dist(c.pos, p) < 14.f) { free = false; break; }
        if (!free) continue;
        int i = ai.spawnCar(e, along, fw, 0);
        if (i < 0) break;
        ai.carsMut()[size_t(i)].style.speedFactor = rng.range(0.85f, 1.1f);
        giveCarDestination(i);
        ++placed;
    }
}

void SimHarness::step(float dt, bool wander) {
    clock.advance(dt);
    ai.setTimeOfDay(clock.hour(), clock.day());
    ai.update(dt);
    if (!wander) return;
    auto& peds = ai.pedsMut();
    for (int i = 0; i < int(peds.size()); ++i) {
        PedAgent& p = peds[size_t(i)];
        if (!p.active || p.move != PedMove::Route || p.action != Action::Routine) continue;
        if (p.route.arrived && !p.route.ticket) givePedDestination(i);
        // Piéton coincé longtemps : nouveau but.
        if (p.stuckTime > 12.f) { p.stuckTime = 0; givePedDestination(i); }
    }
    auto& cars = ai.carsMut();
    for (int i = 0; i < int(cars.size()); ++i) {
        CarAgent& c = cars[size_t(i)];
        if (!c.active) continue;
        // Voiture qui ne trouve plus de chemin (impasse à sens unique...) : on la retire et on en
        // remet une ailleurs, comme le fera la population.
        if (c.pathFails >= 3) {
            ai.despawnCar(i);
            populate(0, 1);
            continue;
        }
        if (c.arrived && !c.ticket) giveCarDestination(i);
        else if (c.path.partial && !c.ticket && c.step >= c.path.count - 2) giveCarDestination(i);
    }
}

// Boîtes orientées : axe de séparation.
bool carsOverlap(const CarAgent& a, const CarAgent& b, float shrink) {
    Vec2 ax[4] = {dirOf(a.heading), rightOf(dirOf(a.heading)), dirOf(b.heading), rightOf(dirOf(b.heading))};
    float ha[2] = {a.length * 0.5f * shrink, a.width * 0.5f * shrink};
    float hb[2] = {b.length * 0.5f * shrink, b.width * 0.5f * shrink};
    Vec2 d = b.pos - a.pos;
    for (const Vec2& axis : ax) {
        float ra = ha[0] * std::fabs(dot(ax[0], axis)) + ha[1] * std::fabs(dot(ax[1], axis));
        float rb = hb[0] * std::fabs(dot(ax[2], axis)) + hb[1] * std::fabs(dot(ax[3], axis));
        if (std::fabs(dot(d, axis)) > ra + rb) return false;
    }
    return true;
}

bool pedInCar(const PedAgent& p, const CarAgent& c, float shrink) {
    Vec2 f = dirOf(c.heading);
    Vec2 d = p.pos - c.pos;
    return std::fabs(dot(d, f)) < c.length * 0.5f * shrink + p.radius * 0.3f &&
           std::fabs(dot(d, rightOf(f))) < c.width * 0.5f * shrink + p.radius * 0.3f;
}

void SimHarness::measure(SimMetrics& m) {
    const auto& cars = ai.cars();
    const auto& peds = ai.peds();
    size_t nc = cars.size();
    if (carHitState_.size() != nc * nc) carHitState_.assign(nc * nc, 0);
    for (size_t i = 0; i < nc; ++i) {
        if (!cars[i].active) continue;
        if (cars[i].waitTime > m.maxCarWait) m.maxCarWait = cars[i].waitTime;
        for (size_t j = i + 1; j < nc; ++j) {
            if (!cars[j].active || distSq(cars[i].pos, cars[j].pos) > 36.f) { carHitState_[i * nc + j] = 0; continue; }
            bool hit = carsOverlap(cars[i], cars[j], 0.92f);
            // On compte chaque nouveau contact une seule fois.
            if (hit && !carHitState_[i * nc + j]) {
                if (cars[i].ghostTimer > 0 || cars[j].ghostTimer > 0) ++m.ghostHits;
                else ++m.carCarHits;
            }
            carHitState_[i * nc + j] = hit;
        }
        for (const PedAgent& p : peds)
            if (p.active && distSq(p.pos, cars[i].pos) < 16.f && pedInCar(p, cars[i], 0.9f)) ++m.carPedHits;
    }
    for (size_t i = 0; i < peds.size(); ++i) {
        if (!peds[i].active) continue;
        for (size_t j = i + 1; j < peds.size(); ++j)
            if (peds[j].active && dist(peds[i].pos, peds[j].pos) < (peds[i].radius + peds[j].radius) * 0.6f) ++m.pedPedHits;
    }
    m.frames++;
}

} // namespace mai
