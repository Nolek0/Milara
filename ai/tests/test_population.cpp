#include "test.h"
#include "sim_harness.h"
#include "milara_ai/json.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mai;

namespace {
// Luca se promène : il suit des chemins piétons entre des lieux au hasard.
struct Walker {
    std::vector<Vec2> pts;
    size_t k = 0;
    void plan(SimHarness& h, Vec2 from) {
        pts.clear();
        k = 0;
        Pathfinder& pf = h.ai.pathfinder();
        GraphSpot a, b;
        a.edge = h.graph->nearestEdge(from, 80.f, EdgePeds, &a.along);
        const Poi& poi = h.graph->pois[h.pedPois[h.rng.below(uint32_t(h.pedPois.size()))]];
        b.edge = h.graph->nearestEdge(poi.door, 80.f, EdgePeds, &b.along);
        Path p;
        if (a.edge == NavGraph::kNone || b.edge == NavGraph::kNone || !pf.solveNow(PathMode::Ped, a, b, p)) return;
        for (int s = 0; s < p.count; ++s) {
            const NavEdge& e = h.graph->edges[p.steps[s].edge];
            for (float d = 0; d <= e.length; d += 3.f) pts.push_back(h.graph->pointAt(p.steps[s].edge, p.steps[s].forward ? d : e.length - d));
        }
    }
    void step(SimHarness& h, float dt) {
        PlayerState& pl = h.world->playerMut();
        Vec2 pos = flat(pl.position);
        if (k >= pts.size()) { plan(h, pos); return; }
        Vec2 to = pts[k] - pos;
        float l = length(to), mv = 1.6f * dt;
        if (l <= mv) { pl.position = lift(pts[k]); ++k; return; }
        pl.position = lift(pos + to / l * mv);
        pl.heading = headingOf(to);
    }
};
} // namespace

TEST(une_journee_de_jeu_complete) {
    SimHarness h;
    CHECK(h.init(mai_test::repoRoot(), {578, -446}, 900.f, 2468));
    std::string err;
    std::string warn;
    Json pj = Json::loadFile(mai_test::repoRoot() + "/assets/ai/population.json", &err);
    CHECK_MSG(err.empty(), "%s", err.c_str());
    // On recrée le monde de l'IA avec la population activée.
    AiConfig cfg = h.ai.config();
    CHECK(loadPopulationSettings(pj, cfg.population, &warn));
    CHECK_MSG(warn.empty(), "%s", warn.c_str());
    cfg.population.enabled = true;
    h.ai.init(h.graph, h.world, cfg);
    h.clock.setTime(0, 0.0);
    h.world->playerMut().position = lift(h.center);
    Walker walker;

    // Vérification du champ de la caméra à chaque apparition / disparition.
    std::vector<uint8_t> was(h.ai.peds().size(), 0);
    std::vector<Vec2> lastPos(h.ai.peds().size());
    std::vector<uint8_t> wasCar(h.ai.cars().size(), 0);
    std::vector<Vec2> lastCar(h.ai.cars().size());
    int spawnSeen = 0, despawnSeen = 0;
    double perHour[24] = {}, carsHour[24] = {};
    int samples[24] = {};
    int activityByHour[24][32] = {};
    double worstMs = 0;
    const int frames = int(WorldClock::kRealSecondsPerDay * 30);
    for (int f = 0; f < frames; ++f) {
        walker.step(h, 1.f / 30.f);
        h.step(1.f / 30.f, false);
        worstMs = std::max(worstMs, h.ai.profiler().stat(AiSystem::Total).msFrame);
        const auto& peds = h.ai.peds();
        for (size_t i = 0; i < peds.size(); ++i) {
            bool now = peds[i].active;
            // Un id différent au même endroit = disparu puis réapparu.
            if (now && !was[i] && h.world->visibleToCamera(lift(peds[i].pos), 0.5f)) { ++spawnSeen; std::printf("  pieton vu en apparaissant a %.0f m\n", dist(peds[i].pos, flat(h.world->player().position))); }
            if (!now && was[i] && h.world->visibleToCamera(lift(lastPos[i]), 0.5f)) ++despawnSeen;
            was[i] = now;
            if (now) lastPos[i] = peds[i].pos;
        }
        const auto& cars = h.ai.cars();
        for (size_t i = 0; i < cars.size(); ++i) {
            bool now = cars[i].active;
            if (now && !wasCar[i] && h.world->visibleToCamera(lift(cars[i].pos), 2.f)) { ++spawnSeen; std::printf("  voiture vue en apparaissant a %.0f m\n", dist(cars[i].pos, flat(h.world->player().position))); }
            if (!now && wasCar[i] && h.world->visibleToCamera(lift(lastCar[i]), 2.f)) ++despawnSeen;
            wasCar[i] = now;
            if (now) lastCar[i] = cars[i].pos;
        }
        if (f % 300 == 0) {
            int hr = int(h.clock.hour()) % 24;
            perHour[hr] += h.ai.activeCount();
            carsHour[hr] += h.ai.activeCarCount();
            samples[hr]++;
            for (const PedAgent& p : peds)
                if (p.active && p.activity >= 0 && p.activity < 32) activityByHour[hr][p.activity]++;
        }
    }
    const PopulationSettings& ps = h.ai.config().population;
    std::printf("  heure : pietons / voitures (moyenne)\n  ");
    for (int hr = 0; hr < 24; ++hr) std::printf("%dh:%.0f/%.0f ", hr, perHour[hr] / std::max(1, samples[hr]), carsHour[hr] / std::max(1, samples[hr]));
    std::printf("\n  apparitions %llu pietons, %llu voitures ; groupes %llu ; disparitions %llu / %llu\n",
                (unsigned long long)h.ai.stats.pedSpawns, (unsigned long long)h.ai.stats.carSpawns,
                (unsigned long long)h.ai.stats.groupsSpawned, (unsigned long long)h.ai.stats.pedDespawns,
                (unsigned long long)h.ai.stats.carDespawns);
    std::printf("  vus apparaitre ou disparaitre : %d / %d ; pire image %.2f ms (Mac)\n", spawnSeen, despawnSeen, worstMs);
    auto top = [&](int hr) {
        int best = -1;
        for (int a = 0; a < int(ps.activities.size()) && a < 32; ++a)
            if (best < 0 || activityByHour[hr][a] > activityByHour[hr][best]) best = a;
        return best >= 0 ? ps.activities[size_t(best)].name.c_str() : "?";
    };
    std::printf("  activite la plus courante : 8h %s, 13h %s, 18h %s, 23h %s, 2h %s\n", top(8), top(13), top(18), top(23), top(2));
    CHECK(h.clock.day() == 1);
    CHECK(spawnSeen == 0);
    CHECK(despawnSeen == 0);
    CHECK(h.ai.stats.groupsSpawned > 5);
    // Plus de monde l'après-midi qu'à 3h du matin.
    CHECK(perHour[13] / std::max(1, samples[13]) > 2.0 * perHour[3] / std::max(1, samples[3]));
    CHECK(carsHour[13] / std::max(1, samples[13]) > carsHour[3] / std::max(1, samples[3]));
    // La nuit, on fait la fête ou on deale, pas de bureaux.
    int office = ps.activityIndex("travail"), party = ps.activityIndex("fete"), deal = ps.activityIndex("deal"), bar = ps.activityIndex("bar");
    CHECK(activityByHour[23][party] + activityByHour[23][deal] + activityByHour[23][bar] > activityByHour[23][office]);
    CHECK(worstMs < 30.0);
}
