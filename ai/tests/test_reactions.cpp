#include "test.h"
#include "sim_harness.h"
#include <cmath>

using namespace mai;

namespace {
struct Road {
    SimHarness h;
    uint32_t edge = NavGraph::kNone;
    Road(uint64_t seed = 7) {
        h.init(mai_test::repoRoot(), {200, 700}, 380.f, seed);
        h.clock.setTime(0, 14.0);
        const NavGraph& g = *h.graph;
        // Une longue rue droite résidentielle à double sens, une voie par sens.
        for (uint32_t e = 0; e < g.edges.size(); ++e) {
            const NavEdge& ed = g.edges[e];
            if (ed.pointCount != 2 || ed.length < 55 || RoadKind(ed.kind) != RoadKind::Residential) continue;
            if ((ed.flags & (EdgeOneWay | EdgeIsolated)) || ed.lanesAB != 1 || ed.lanesBA != 1) continue;
            if (dist(g.nodes[ed.a].pos, h.center) > 350) continue;
            edge = e;
            break;
        }
        h.world->playerMut().position = lift(g.pointAt(edge, 3.f) + Vec2(0, 0.f) + Vec2(500, 500)); // Luca loin par défaut
    }
    float len() const { return h.graph->edges[edge].length; }
    void run(float s) { for (int f = 0; f < int(s * 30); ++f) h.step(1.f / 30.f, false); }
    const CarAgent* car(EntityId id) { int i = h.ai.findCar(id); return i >= 0 ? &h.ai.cars()[size_t(i)] : nullptr; }
};
} // namespace

TEST(reaction_klaxon_et_depassement) {
    Road r;
    CHECK(r.edge != NavGraph::kNone);
    int parked = r.h.ai.spawnCar(r.edge, 28.f, true, 0);
    r.h.ai.carsMut()[size_t(parked)].parked = true;
    EntityId parkedId = r.h.ai.cars()[size_t(parked)].id;
    int c = r.h.ai.spawnCar(r.edge, 6.f, true, 0);
    r.h.ai.carsMut()[size_t(c)].driverPers.aggression = 0.8f;
    r.h.ai.carsMut()[size_t(c)].style.hornPatience = 2.f;
    EntityId id = r.h.ai.cars()[size_t(c)].id;
    r.h.ai.carGoTo(c, r.edge, r.len() - 4.f, true);
    bool overlap = false;
    for (int f = 0; f < 40 * 30; ++f) {
        r.h.step(1.f / 30.f, false);
        const CarAgent* a = r.car(id);
        const CarAgent* b = r.car(parkedId);
        if (a && b && carsOverlap(*a, *b, 0.92f)) overlap = true;
    }
    const CarAgent* a = r.car(id);
    const CarAgent* b = r.car(parkedId);
    CHECK(r.h.ai.stats.horns > 0);
    CHECK(r.h.ai.stats.overtakes > 0);
    CHECK(a && b && a->s > b->s + 4.f);
    CHECK(!overlap);
}

TEST(reaction_accrochage_colere_au_volant) {
    for (int angry = 0; angry < 2; ++angry) {
        Road r;
        int c = r.h.ai.spawnCar(r.edge, 6.f, true, 0);
        CarAgent& car = r.h.ai.carsMut()[size_t(c)];
        car.driverPers.aggression = angry ? 0.9f : 0.1f;
        car.driverPers.bravery = angry ? 0.8f : 0.3f;
        EntityId id = car.id;
        r.h.ai.carGoTo(c, r.edge, r.len() - 4.f, true);
        r.run(2.f);
        PlayerState& pl = r.h.world->playerMut();
        const CarAgent* cc = r.car(id);
        pl.position = lift(cc->pos - dirOf(cc->heading) * 5.f);
        pl.inVehicle = true;
        GameEvent hit;
        hit.type = EventType::VehicleHit;
        hit.source = kPlayerId;
        hit.target = id;
        hit.position = lift(cc->pos);
        hit.strength = 0.4f;
        r.h.ai.pushEvent(hit);
        r.run(3.f);
        if (angry) {
            CHECK(r.h.ai.stats.roadRages == 1);
            int driver = -1;
            for (int i = 0; i < int(r.h.ai.peds().size()); ++i)
                if (r.h.ai.peds()[size_t(i)].active) driver = i;
            CHECK(driver >= 0);
            if (driver >= 0) {
                Action a = r.h.ai.peds()[size_t(driver)].action;
                CHECK_MSG(a == Action::Fight || a == Action::Insult || a == Action::Shove, "%s", actionName(a));
            }
        } else {
            CHECK(r.h.ai.stats.roadRages == 0);
            CHECK(r.car(id) && r.car(id)->speed > 0.5f);
        }
    }
}

TEST(reaction_vol_de_voiture) {
    Road r;
    int c = r.h.ai.spawnCar(r.edge, 20.f, true, 0);
    EntityId id = r.h.ai.cars()[size_t(c)].id;
    PlayerState& pl = r.h.world->playerMut();
    pl.position = lift(r.h.ai.cars()[size_t(c)].pos + Vec2(0, 2.f));
    pl.outfitId = 7;
    GameEvent jack;
    jack.type = EventType::VehicleJacked;
    jack.source = kPlayerId;
    jack.target = id;
    jack.position = pl.position;
    r.h.ai.pushEvent(jack);
    r.run(2.f);
    CHECK(r.h.ai.findCar(id) < 0); // le jeu a pris la voiture
    CHECK(r.h.ai.stats.carsJacked == 1);
    int driver = -1;
    for (int i = 0; i < int(r.h.ai.peds().size()); ++i) if (r.h.ai.peds()[size_t(i)].active) driver = i;
    CHECK(driver >= 0);
    if (driver >= 0) {
        const PedAgent& p = r.h.ai.peds()[size_t(driver)];
        CHECK(p.mind.witness.valid && p.mind.witness.outfitId == 7);
        CHECK_MSG(p.action != Action::Routine && p.action != Action::Idle, "%s", actionName(p.action));
    }
}

TEST(reaction_coups_de_feu_dans_la_circulation) {
    SimHarness h;
    CHECK(h.init(mai_test::repoRoot(), {578, -446}, 160.f, 31));
    h.populate(0, 25);
    for (int f = 0; f < 10 * 30; ++f) h.step(1.f / 30.f);
    GameEvent shot;
    shot.type = EventType::Gunshot;
    shot.source = kPlayerId;
    shot.position = lift(h.center);
    for (int k = 0; k < 3; ++k) {
        h.ai.pushEvent(shot);
        for (int f = 0; f < 10; ++f) h.step(1.f / 30.f);
    }
    for (int f = 0; f < 5 * 30; ++f) h.step(1.f / 30.f);
    int panicking = 0;
    for (const CarAgent& c : h.ai.cars()) panicking += c.active && c.panicking;
    std::printf("  %d voitures en fuite, %llu abandonnees\n", panicking, (unsigned long long)h.ai.stats.carsAbandoned);
    CHECK(panicking + int(h.ai.stats.carsAbandoned) > 0);
}

TEST(reaction_plongeon_devant_une_voiture) {
    Road r;
    const NavGraph& g = *r.h.graph;
    Vec2 dir;
    Vec2 spot = g.pointAt(r.edge, r.len() * 0.7f, &dir);
    int p = r.h.ai.spawnPed(spot);
    r.h.ai.pedsMut()[size_t(p)].heading = headingOf(-dir);
    r.h.ai.forceAction(p, Action::Idle);
    PlayerState& pl = r.h.world->playerMut();
    pl.inVehicle = true;
    Vec2 start = spot - dir * 25.f;
    pl.velocity = dir * 12.f;
    float minD = 1e9f;
    for (int f = 0; f < 4 * 30; ++f) {
        pl.position = lift(start + dir * (12.f * float(f) / 30.f));
        r.h.step(1.f / 30.f, false);
        minD = minf(minD, dist(flat(pl.position), r.h.ai.peds()[size_t(p)].pos));
    }
    std::printf("  distance minimale voiture/pieton : %.1f m\n", minD);
    CHECK(r.h.ai.stats.dives > 0);
    CHECK(minD > 1.8f);
}

TEST(reaction_temoin_reconnait_luca) {
    Road r;
    const NavGraph& g = *r.h.graph;
    Vec2 dir;
    Vec2 a = g.pointAt(r.edge, 5.f, &dir) + rightOf(dir) * g.sidewalkOffset(r.edge);
    Vec2 b = g.pointAt(r.edge, 20.f) + rightOf(dir) * g.sidewalkOffset(r.edge);
    int w = r.h.ai.spawnPed(a);
    PedAgent& wp = r.h.ai.pedsMut()[size_t(w)];
    wp.mind.pers.civic = 0.95f;
    wp.mind.pers.bravery = 0.6f;
    wp.heading = headingOf(b - a);
    int victim = r.h.ai.spawnPed(b + dir * 1.f);
    PlayerState& pl = r.h.world->playerMut();
    pl.position = lift(b);
    pl.outfitId = 11;
    r.run(0.05f);
    GameEvent punch;
    punch.type = EventType::Punch;
    punch.source = kPlayerId;
    punch.target = r.h.ai.peds()[size_t(victim)].id;
    punch.position = lift(b);
    r.h.ai.pushEvent(punch);
    r.run(25.f);
    CHECK(r.h.ai.policeReports().size() >= 1);
    // Luca revient ailleurs, avec une autre tenue : pas reconnu.
    uint64_t before = r.h.ai.stats.recognitions;
    size_t reports = r.h.ai.policeReports().size();
    PedAgent& wq = r.h.ai.pedsMut()[size_t(w)];
    pl.outfitId = 12;
    pl.position = lift(wq.pos + dirOf(wq.heading) * 8.f);
    r.run(3.f);
    CHECK(r.h.ai.stats.recognitions == before);
    // Même tenue qu'au moment du crime : reconnu, nouvel appel.
    pl.outfitId = 11;
    PedAgent& wr = r.h.ai.pedsMut()[size_t(w)];
    pl.position = lift(wr.pos + dirOf(wr.heading) * 8.f);
    r.run(15.f);
    CHECK(r.h.ai.stats.recognitions >= 1);
    CHECK_MSG(r.h.ai.policeReports().size() > reports, "%s", r.h.ai.explainPed(w).c_str());
}
