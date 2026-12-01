#include "test.h"
#include "sim_harness.h"
#include <cmath>

using namespace mai;

namespace {
struct Drive {
    SimHarness h;
    Drive(uint64_t seed = 21) {
        h.init(mai_test::repoRoot(), {578, -446}, 500.f, seed);
        h.clock.setTime(0, 14.0);
        h.world->playerMut().position = lift(h.center + Vec2(800, 800));
    }
    void run(float s) { for (int f = 0; f < int(s * 30); ++f) h.step(1.f / 30.f, false); }
    uint32_t street(Vec2 near, float minLen, bool twoWay) {
        // (les tronçons du graphe font 60 m au plus)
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
        CHECK(best != NavGraph::kNone);
        return best;
    }
    const CarAgent& car(int i) { return h.ai.cars()[size_t(i)]; }
};
} // namespace

TEST(conduite_styles) {
    Drive d;
    int c = d.h.ai.spawnCar(d.street(d.h.center, 30, false), 5.f, true, 0);
    CHECK(d.h.ai.setDriveStyle(c, "presse"));
    float fast = d.car(c).style.speedFactor;
    CHECK(d.h.ai.setDriveStyle(c, "prudent"));
    CHECK(d.car(c).style.speedFactor < fast);
    CHECK(d.car(c).style.headway > 1.5f);
    CHECK(!d.h.ai.setDriveStyle(c, "inconnu"));
}

TEST(conduite_poursuite) {
    Drive d;
    uint32_t e = d.street(d.h.center, 40, false);
    int target = d.h.ai.spawnCar(e, d.h.graph->edges[e].length * 0.6f, true, 0);
    uint32_t far = d.street(d.h.center + Vec2(500, 300), 30, false);
    d.h.ai.carGoTo(target, far, 10.f, true);
    d.run(6.f);
    // Le poursuivant part de la route de départ, 6 s plus tard.
    int chaser = d.h.ai.spawnCar(e, 2.f, true, 0);
    d.h.ai.carChase(chaser, d.car(target).id, true);
    float start = dist(d.car(chaser).pos, d.car(target).pos), minD = start;
    for (int f = 0; f < 60 * 30; ++f) {
        d.h.step(1.f / 30.f, false);
        minD = minf(minD, dist(d.car(chaser).pos, d.car(target).pos));
    }
    std::printf("  distance au depart %.0f m, minimum %.1f m, images en conduite libre %llu, contacts %llu\n", start, minD,
                (unsigned long long)d.h.ai.stats.freeDriveFrames, (unsigned long long)d.h.ai.stats.rams);
    CHECK(minD < 12.f);
    CHECK(d.h.ai.stats.freeDriveFrames > 0);
}

TEST(conduite_fuite) {
    Drive d;
    uint32_t e = d.street(d.h.center, 40, false);
    int runner = d.h.ai.spawnCar(e, d.h.graph->edges[e].length * 0.7f, true, 0);
    int chaser = d.h.ai.spawnCar(e, 3.f, true, 0);
    d.h.ai.setDriveStyle(chaser, "prudent");
    d.h.ai.carFlee(runner, d.car(chaser).id);
    // Le poursuivant va simplement là où était le fuyard.
    float along;
    uint32_t te = d.h.graph->nearestDriveEdge(d.car(runner).pos, 30.f, &along);
    d.h.ai.carGoTo(chaser, te, along, true);
    float start = dist(d.car(chaser).pos, d.car(runner).pos);
    d.run(40.f);
    float end = dist(d.car(chaser).pos, d.car(runner).pos);
    std::printf("  ecart %.0f m -> %.0f m\n", start, end);
    CHECK(end > start + 30.f);
}

TEST(conduite_sirene_on_se_range) {
    Drive d;
    uint32_t e = d.street(d.h.center, 50, false);
    int front = d.h.ai.spawnCar(e, 35.f, true, 0);
    d.h.ai.carGoTo(front, e, d.h.graph->edges[e].length - 2.f, true);
    int cop = d.h.ai.spawnCar(e, 5.f, true, 0);
    d.h.ai.carsMut()[size_t(cop)].police = true;
    d.h.ai.carsMut()[size_t(cop)].siren = true;
    d.h.ai.setDriveStyle(cop, "police");
    d.h.ai.carGoTo(cop, e, d.h.graph->edges[e].length - 2.f, true);
    d.h.ai.carsMut()[size_t(front)].style.speedFactor = 0.5f; // il roule doucement : la police le rattrape
    float baseLat = d.car(front).lateral, maxLat = baseLat;
    for (int f = 0; f < 6 * 30; ++f) {
        d.h.step(1.f / 30.f, false);
        maxLat = maxf(maxLat, d.car(front).targetLateral);
    }
    CHECK(d.h.ai.stats.pullOvers >= 1);
    CHECK(maxLat > baseLat + 0.3f);
    d.run(6.f);
    CHECK_MSG(d.car(cop).s > d.car(front).s || d.car(cop).step > d.car(front).step, "la police n'a pas double");
}

TEST(conduite_se_degager) {
    Drive d;
    uint32_t e = d.street(d.h.center, 45, true);
    float len = d.h.graph->edges[e].length;
    // Rue barrée : deux voitures garées côte à côte.
    for (int k = 0; k < 2; ++k) {
        int b = d.h.ai.spawnCar(e, len * 0.7f, k == 0, 0);
        d.h.ai.carsMut()[size_t(b)].parked = true;
    }
    int c = d.h.ai.spawnCar(e, 6.f, true, 0);
    uint32_t far = d.street(d.h.center + Vec2(300, -300), 30, false);
    d.h.ai.carGoTo(c, far, 10.f, true);
    Vec2 block = d.h.graph->pointAt(e, len * 0.7f);
    d.run(50.f);
    std::printf("  degagements %llu, distance au barrage %.0f m\n", (unsigned long long)d.h.ai.stats.unstuck, dist(d.car(c).pos, block));
    CHECK(d.h.ai.stats.unstuck >= 1);
    CHECK(dist(d.car(c).pos, block) > 25.f);
    CHECK(d.car(c).waitTime < 10.f);
}
