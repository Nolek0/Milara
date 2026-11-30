#include "test.h"
#include "sim_harness.h"
#include "milara_ai/traffic.h"
#include <cmath>
#include <cstdio>

using namespace mai;

static bool pathContinuous(const NavGraph& g, const Path& p) {
    for (int k = 0; k + 1 < p.count; ++k) {
        const NavEdge& a = g.edges[p.steps[k].edge];
        const NavEdge& b = g.edges[p.steps[k + 1].edge];
        uint32_t endA = p.steps[k].forward ? a.b : a.a;
        uint32_t startB = p.steps[k + 1].forward ? b.a : b.b;
        if (endA != startB) return false;
    }
    return true;
}

TEST(chemins_voitures_et_pietons) {
    const NavGraph* g = SimHarness::sharedGraph(mai_test::repoRoot());
    CHECK(g != nullptr);
    if (!g) return;
    Pathfinder pf;
    pf.init(g);
    Rng rng(11);
    int okCar = 0, okPed = 0, tries = 60, discont = 0;
    for (int t = 0; t < tries; ++t) {
        uint32_t a, b;
        do { a = rng.below(uint32_t(g->edges.size())); } while (g->edges[a].flags & EdgeIsolated || !(g->edges[a].flags & EdgeCars));
        do { b = rng.below(uint32_t(g->edges.size())); } while (g->edges[b].flags & EdgeIsolated || !(g->edges[b].flags & EdgeCars));
        Path p;
        GraphSpot from{a, g->edges[a].length * 0.5f, -1}, to{b, g->edges[b].length * 0.5f, -1};
        if (pf.solveNow(PathMode::Car, from, to, p) && p.valid) {
            ++okCar;
            if (!pathContinuous(*g, p)) ++discont;
            CHECK(p.steps[0].edge == a);
            if (!p.partial) CHECK(p.steps[p.count - 1].edge == b);
        }
        // Piétons : départ et arrivée sur des rues où l'on marche.
        do { a = rng.below(uint32_t(g->edges.size())); } while (!(g->edges[a].flags & EdgePeds) || (g->edges[a].flags & EdgeIsolated));
        do { b = rng.below(uint32_t(g->edges.size())); } while (!(g->edges[b].flags & EdgePeds) || (g->edges[b].flags & EdgeIsolated));
        from = {a, g->edges[a].length * 0.5f, -1};
        to = {b, g->edges[b].length * 0.5f, -1};
        if (pf.solveNow(PathMode::Ped, from, to, p) && p.valid) {
            ++okPed;
            if (!pathContinuous(*g, p)) ++discont;
        }
    }
    CHECK_MSG(okCar == tries, "%d/%d chemins voiture", okCar, tries);
    CHECK_MSG(okPed >= tries * 9 / 10, "%d/%d chemins pieton", okPed, tries);
    CHECK_MSG(discont == 0, "%d chemins discontinus", discont);
    std::printf("  noeuds explores en moyenne : %.0f par chemin\n", double(pf.totalExpansions()) / (2.0 * tries));
}

TEST(chemins_etales_sur_plusieurs_images) {
    const NavGraph* g = SimHarness::sharedGraph(mai_test::repoRoot());
    if (!g) return;
    Pathfinder pf;
    pf.init(g, 64);
    Rng rng(5);
    std::vector<Pathfinder::Ticket> tickets;
    for (int t = 0; t < 40; ++t) {
        uint32_t a, b;
        do { a = rng.below(uint32_t(g->edges.size())); } while (!(g->edges[a].flags & EdgeCars) || (g->edges[a].flags & EdgeIsolated));
        do { b = rng.below(uint32_t(g->edges.size())); } while (!(g->edges[b].flags & EdgeCars) || (g->edges[b].flags & EdgeIsolated));
        tickets.push_back(pf.request(PathMode::Car, {a, 1.f, -1}, {b, 1.f, -1}));
    }
    int frames = 0;
    while (pf.queued() > 0 && frames < 2000) {
        pf.update(2000);
        ++frames;
    }
    int done = 0;
    for (auto t : tickets) {
        Path p;
        if (pf.take(t, p) && p.valid) ++done;
    }
    CHECK(done == 40);
    std::printf("  40 chemins longs en %d images (budget 2000 noeuds par image)\n", frames);
    CHECK(frames < 600);
}

TEST(feux_jamais_deux_verts) {
    const NavGraph* g = SimHarness::sharedGraph(mai_test::repoRoot());
    if (!g) return;
    for (size_t s = 0; s < g->signals.size(); s += 7) {
        const Signal& sig = g->signals[s];
        for (double t = 0; t < 200; t += 0.25) {
            LightState a = signalState(sig, 0, t), b = signalState(sig, 1, t);
            CHECK(!(a.light != Light::Red && b.light != Light::Red));
            // Les piétons ne traversent jamais devant un groupe au vert.
            if (pedestriansMayCross(sig, 0, t, 5.f)) CHECK(a.light == Light::Red);
        }
    }
}

// Le test demandé : 10 minutes simulées, piétons et voitures, aucune collision, aucun blocage.
TEST(circulation_10_minutes_sans_collision) {
    SimHarness h;
    CHECK(h.init(mai_test::repoRoot(), {-60, -40}, 380.f, 2026));
    h.populate(140, 60);
    SimMetrics m;
    const float dt = 1.f / 30.f;
    const int frames = 10 * 60 * 30;
    double worst = 0;
    for (int f = 0; f < frames; ++f) {
        h.step(dt);
        if (f % 3 == 0) h.measure(m);
        worst = std::max(worst, h.ai.profiler().stat(AiSystem::Total).msFrame);
    }
    int stuck = 0;
    for (const CarAgent& c : h.ai.cars()) if (c.active && c.waitTime > 120.f) ++stuck;
    std::printf("  arrivees : %llu pietons, %llu voitures ; traversees : %llu ; echecs de chemin : %llu\n",
                (unsigned long long)h.ai.stats.pedArrivals, (unsigned long long)h.ai.stats.carArrivals,
                (unsigned long long)h.ai.stats.crossings, (unsigned long long)h.ai.stats.pathFailures);
    std::printf("  chocs voiture/voiture %d, voiture/pieton %d, pieton/pieton %d ; attente max %.0f s ; bloquees %d\n",
                m.carCarHits, m.carPedHits, m.pedPedHits, m.maxCarWait, stuck);
    std::printf("  interblocages resolus : %llu (frolements pendant la sortie : %d)\n", (unsigned long long)h.ai.stats.deadlocks, m.ghostHits);
    const Profiler& p = h.ai.profiler();
    std::printf("  temps IA (Mac) : %.3f ms en moyenne, %.3f ms au pire ; ops : %.0f par image\n", p.avgMs(AiSystem::Total), worst,
                p.avgOps(AiSystem::PedMovement) + p.avgOps(AiSystem::CarMovement) + p.avgOps(AiSystem::Pathfinding));
    CHECK(m.carCarHits == 0);
    CHECK(m.carPedHits == 0);
    CHECK(m.pedPedHits < 5);
    CHECK(stuck == 0);
    CHECK(h.ai.stats.carArrivals > 60);
    CHECK(h.ai.stats.pedArrivals > 100);
}
