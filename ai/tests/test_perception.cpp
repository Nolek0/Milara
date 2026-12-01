#include "test.h"
#include "sim_harness.h"
#include <cmath>

using namespace mai;

namespace {
// Trouve une longue rue droite, sans immeuble entre deux points à 'gap' mètres.
bool straightStreet(SimHarness& h, float gap, Vec2& a, Vec2& b) {
    const NavGraph& g = *h.graph;
    for (uint32_t e = 0; e < g.edges.size(); ++e) {
        const NavEdge& ed = g.edges[e];
        if (ed.pointCount != 2 || ed.length < gap + 4 || !(ed.flags & EdgeSidewalks)) continue;
        if (dist(g.nodes[ed.a].pos, h.center) > 300) continue;
        a = g.pointAt(e, 2.f);
        b = g.pointAt(e, 2.f + gap);
        if (!h.world->raycast(lift(a, 1.6f), lift(b, 1.2f)).blocked) return true;
    }
    return false;
}
struct Scene {
    SimHarness h;
    int ped = -1;
    bool ok = false;
    Scene() {
        ok = h.init(mai_test::repoRoot(), {200, 700}, 380.f, 77);
        h.clock.setTime(0, 12.0);
    }
    void run(float seconds) {
        for (int f = 0; f < int(seconds * 30); ++f) { h.clock.advance(1.0 / 30.0); h.ai.update(1.f / 30.f); }
    }
    PedMind& mind() { return h.ai.pedsMut()[size_t(ped)].mind; }
};
} // namespace

TEST(vue_devant_et_derriere) {
    for (int facing = 0; facing < 2; ++facing) {
        Scene s;
        CHECK(s.ok);
        Vec2 a, b;
        CHECK(straightStreet(s.h, 15.f, a, b));
        s.ped = s.h.ai.spawnPed(a);
        auto& p = s.h.ai.pedsMut()[size_t(s.ped)];
        p.heading = headingOf(facing == 0 ? b - a : a - b);
        s.h.world->playerMut().position = lift(b);
        s.run(1.5f);
        bool knows = s.mind().find(MemKind::Player, kPlayerId) != nullptr;
        if (facing == 0) CHECK_MSG(knows, "devrait voir Luca de face");
        else CHECK_MSG(!knows, "ne devrait pas voir Luca dans son dos");
    }
}

TEST(vue_nuit_et_murs) {
    // De jour à 28 m on voit, de nuit (rue éclairée) non.
    for (int night = 0; night < 2; ++night) {
        Scene s;
        Vec2 a, b;
        CHECK(straightStreet(s.h, 28.f, a, b));
        if (night) s.h.clock.setTime(0, 23.5);
        s.ped = s.h.ai.spawnPed(a);
        s.h.ai.pedsMut()[size_t(s.ped)].heading = headingOf(b - a);
        s.h.world->playerMut().position = lift(b);
        s.run(3.f);
        bool knows = s.mind().find(MemKind::Player, kPlayerId) != nullptr;
        CHECK_MSG(knows == (night == 0), "nuit=%d voit=%d", night, int(knows));
    }
    // Un immeuble entre les deux : rien.
    Scene s;
    const CityMap* map = SimHarness::sharedMap(mai_test::repoRoot());
    bool tested = false;
    for (size_t bi = 0; bi < map->buildings.size() && !tested; bi += 13) {
        const auto& bd = map->buildings[bi];
        Vec2 c(0, 0);
        for (Vec2 q : bd.outline) c += q;
        c = c / float(bd.outline.size());
        if (dist(c, s.h.center) > 300 || !s.h.world->insideBuilding(c)) continue;
        Vec2 a = c + Vec2(-14, 0), b = c + Vec2(14, 0);
        if (s.h.world->insideBuilding(a) || s.h.world->insideBuilding(b)) continue;
        if (!s.h.world->raycast(lift(a, 1.6f), lift(b, 1.2f)).blocked) continue;
        s.ped = s.h.ai.spawnPed(a);
        s.h.ai.pedsMut()[size_t(s.ped)].heading = 0.f;
        s.h.world->playerMut().position = lift(b);
        s.run(2.f);
        CHECK(s.mind().find(MemKind::Player, kPlayerId) == nullptr);
        tested = true;
    }
    CHECK(tested);
}

TEST(ouie_et_oubli) {
    Scene s;
    Vec2 a, b;
    CHECK(straightStreet(s.h, 15.f, a, b));
    s.ped = s.h.ai.spawnPed(a);
    s.h.ai.pedsMut()[size_t(s.ped)].mind.pers.bravery = 0.3f;
    s.h.world->playerMut().position = lift(a + Vec2(500, 500)); // Luca loin
    // Un cri à 80 m : trop loin. Un coup de feu à 80 m : entendu.
    Vec2 far = a + normalizeOr(b - a, {1, 0}) * 80.f;
    GameEvent scream;
    scream.type = EventType::Scream;
    scream.source = 999;
    scream.position = lift(far);
    s.h.ai.pushEvent(scream);
    s.run(0.5f);
    CHECK(s.mind().find(MemKind::Scream, kNoEntity) == nullptr);
    GameEvent shot;
    shot.type = EventType::Gunshot;
    shot.source = 999;
    shot.position = lift(far);
    s.h.ai.pushEvent(shot);
    s.run(0.5f);
    const MemoryRecord* r = nullptr;
    for (const auto& m : s.mind().mem) if (m.kind == MemKind::Gunfire) r = &m;
    CHECK(r != nullptr);
    if (r) {
        CHECK(r->flags & (MemHeard | MemSeen));
        CHECK(dist(r->pos, far) < 25.f); // entendu : position approximative
    }
    CHECK(s.mind().emo.fear > 0.15f);
    // 4 minutes plus tard, c'est oublié et la peur est retombée.
    s.run(240.f);
    bool still = false;
    for (const auto& m : s.mind().mem) still = still || m.kind == MemKind::Gunfire;
    CHECK(!still);
    CHECK(s.mind().emo.fear < 0.05f);
}

TEST(ne_sait_que_ce_qu_il_a_percu) {
    Scene s;
    Vec2 a, b;
    CHECK(straightStreet(s.h, 15.f, a, b));
    s.ped = s.h.ai.spawnPed(a);
    s.h.ai.pedsMut()[size_t(s.ped)].heading = headingOf(b - a);
    s.h.world->playerMut().position = lift(b);
    s.run(1.5f);
    const MemoryRecord* r = s.mind().find(MemKind::Player, kPlayerId);
    CHECK(r != nullptr);
    // Luca part derrière le PNJ (hors de sa vue) : le PNJ garde l'ancienne position.
    Vec2 hidden = a - normalizeOr(b - a, {1, 0}) * 30.f;
    s.h.world->playerMut().position = lift(hidden);
    s.run(2.f);
    r = s.mind().find(MemKind::Player, kPlayerId);
    CHECK(r != nullptr);
    if (r) {
        CHECK(dist(r->pos, b) < 1.f);
        CHECK(dist(r->pos, hidden) > 20.f);
    }
}

TEST(temoin_et_bousculades) {
    Scene s;
    Vec2 a, b;
    CHECK(straightStreet(s.h, 12.f, a, b));
    int witness = s.h.ai.spawnPed(a);
    s.h.ai.pedsMut()[size_t(witness)].heading = headingOf(b - a);
    int victim = s.h.ai.spawnPed(b + Vec2(1, 0));
    PlayerState& pl = s.h.world->playerMut();
    pl.position = lift(b);
    pl.outfitId = 42;
    s.run(0.3f);
    GameEvent punch;
    punch.type = EventType::Punch;
    punch.source = kPlayerId;
    punch.target = s.h.ai.peds()[size_t(victim)].id;
    punch.position = lift(b + Vec2(0.5f, 0));
    s.h.ai.pushEvent(punch);
    s.run(0.5f);
    const PedMind& wm = s.h.ai.peds()[size_t(witness)].mind;
    CHECK(wm.witness.valid);
    CHECK(wm.witness.outfitId == 42);
    const MemoryRecord* r = wm.find(MemKind::Player, kPlayerId);
    CHECK(r && (r->flags & MemCrime));
    // La victime le sait directement, même sans regarder.
    const PedMind& vm = s.h.ai.peds()[size_t(victim)].mind;
    CHECK(vm.find(MemKind::Player, kPlayerId) && (vm.find(MemKind::Player, kPlayerId)->flags & MemAttackedMe));
    CHECK(vm.emo.anger > 0.25f);
    // Bousculades répétées : de plus en plus énervé.
    Scene s2;
    int p = s2.h.ai.spawnPed(a);
    float prev = 0;
    bool rising = true;
    for (int k = 0; k < 4; ++k) {
        GameEvent bump;
        bump.type = EventType::Bump;
        bump.source = kPlayerId;
        bump.target = s2.h.ai.peds()[size_t(p)].id;
        bump.position = lift(a);
        s2.h.ai.pushEvent(bump);
        s2.run(0.2f);
        float anger = s2.h.ai.peds()[size_t(p)].mind.emo.anger;
        rising = rising && anger > prev;
        prev = anger;
    }
    CHECK(rising);
    CHECK(prev > 0.5f);
}
