#include "test.h"
#include "sim_harness.h"
#include <cmath>

using namespace mai;

namespace {
struct Stage {
    SimHarness h;
    Vec2 a, b;
    Stage(uint64_t seed = 99) {
        h.init(mai_test::repoRoot(), {-60, -40}, 380.f, seed);
        h.clock.setTime(0, 14.0);
        const NavGraph& g = *h.graph;
        for (uint32_t e = 0; e < g.edges.size(); ++e) {
            const NavEdge& ed = g.edges[e];
            if (ed.pointCount != 2 || ed.length < 30 || !(ed.flags & EdgeSidewalks) || dist(g.nodes[ed.a].pos, h.center) > 300) continue;
            Vec2 dir;
            Vec2 axis = g.pointAt(e, 4.f, &dir);
            a = axis + rightOf(dir) * g.sidewalkOffset(e);
            b = g.pointAt(e, 22.f) + rightOf(dir) * g.sidewalkOffset(e);
            if (!h.world->raycast(lift(a, 1.6f), lift(b, 1.2f)).blocked) break;
        }
        h.world->playerMut().position = lift(b);
    }
    int ped(Vec2 at, float bravery, float aggression, float civic = 0.5f, float nerv = 0.4f) {
        int i = h.ai.spawnPed(at);
        PedAgent& p = h.ai.pedsMut()[size_t(i)];
        p.mind.pers.bravery = bravery;
        p.mind.pers.aggression = aggression;
        p.mind.pers.civic = civic;
        p.mind.pers.nervousness = nerv;
        p.heading = headingOf(flat(h.world->player().position) - at);
        h.ai.forceAction(i, Action::Idle);
        return i;
    }
    void run(float s) { for (int f = 0; f < int(s * 30); ++f) h.step(1.f / 30.f, false); }
    const PedAgent& P(int i) { return h.ai.peds()[size_t(i)]; }
    void playerEvent(EventType t, int target, float strength = 1.f) {
        GameEvent e;
        e.type = t;
        e.source = kPlayerId;
        e.target = target >= 0 ? P(target).id : kNoEntity;
        e.position = target >= 0 ? lift(P(target).pos) : h.world->player().position;
        e.strength = strength;
        h.ai.pushEvent(e);
    }
};
bool isFearful(Action a) { return a == Action::Flee || a == Action::Hide || a == Action::Cower; }
} // namespace

TEST(decision_coup_de_feu_fait_fuir) {
    Stage s;
    int fear = 0, n = 0, kinds[int(Action::Count)] = {};
    for (int k = 0; k < 24; ++k) {
        Vec2 at = s.a + Vec2(float(k % 6) * 2.f, float(k / 6) * 2.f);
        int i = s.ped(at, 0.1f + 0.03f * k, 0.2f, 0.5f, 0.2f + 0.03f * k);
        (void)i;
    }
    s.run(0.5f);
    s.h.world->playerMut().weaponDrawn = true;
    s.playerEvent(EventType::Gunshot, -1);
    s.run(1.5f);
    for (const PedAgent& p : s.h.ai.peds()) {
        if (!p.active) continue;
        ++n;
        fear += isFearful(p.action);
        kinds[int(p.action)]++;
    }
    std::printf("  fuite %d, abri %d, recroqueville %d, mains en l'air %d, autres %d (sur %d)\n", kinds[int(Action::Flee)],
                kinds[int(Action::Hide)], kinds[int(Action::Cower)], kinds[int(Action::HandsUp)],
                n - fear - kinds[int(Action::HandsUp)], n);
    CHECK(fear >= n * 3 / 4);
    CHECK(kinds[int(Action::Flee)] > 0);
    // Ils courent.
    s.run(2.f);
    int running = 0;
    for (const PedAgent& p : s.h.ai.peds()) running += p.active && length(p.vel) > 2.5f;
    CHECK(running > 0);
}

TEST(decision_braque_mains_en_l_air_ou_fuite) {
    for (int brave = 0; brave < 2; ++brave) {
        Stage s;
        int i = s.ped(s.a + (s.b - s.a) * 0.6f, brave ? 0.95f : 0.1f, 0.2f, 0.5f, brave ? 0.1f : 0.8f);
        s.run(0.3f);
        PlayerState& pl = s.h.world->playerMut();
        pl.weaponDrawn = true;
        pl.aiming = true;
        pl.aimTarget = s.P(i).id;
        s.run(1.f);
        Action a = s.P(i).action;
        if (!brave) CHECK_MSG(a == Action::HandsUp || a == Action::Cower, "peureux : %s", actionName(a));
        else CHECK_MSG(a == Action::Flee || a == Action::Hide, "courageux : %s", actionName(a));
    }
}

TEST(decision_bousculade_insulte_puis_bagarre) {
    Stage s;
    int i = s.ped(s.b + Vec2(1.f, 0), 0.8f, 0.85f);
    s.run(0.3f);
    s.playerEvent(EventType::Bump, i, 0.5f);
    s.run(0.5f);
    Action first = s.P(i).action;
    CHECK_MSG(first == Action::Insult || first == Action::Shove, "1re bousculade : %s", actionName(first));
    // Il recommence : la colère monte jusqu'à pousser ou frapper.
    bool escalated = false;
    for (int k = 0; k < 4 && !escalated; ++k) {
        s.run(1.2f);
        s.playerEvent(EventType::Bump, i, 0.6f);
        s.run(0.6f);
        escalated = s.P(i).action == Action::Shove || s.P(i).action == Action::Fight;
    }
    CHECK(escalated);
    // Le jeu reçoit la poussée ou les coups visant Luca.
    s.run(2.f);
    GameEvent out[64];
    int n = s.h.ai.drainOutgoing(out, 64), atLuca = 0;
    for (int k = 0; k < n; ++k)
        if ((out[k].type == EventType::Bump || out[k].type == EventType::Punch) && out[k].target == kPlayerId) ++atLuca;
    CHECK(atLuca > 0);
    std::printf("%s", s.h.ai.explainPed(i).c_str());
}

TEST(decision_frappe_riposte_ou_fuite) {
    for (int tough = 0; tough < 2; ++tough) {
        Stage s;
        int i = s.ped(s.b + Vec2(1.f, 0), tough ? 0.9f : 0.1f, tough ? 0.9f : 0.05f, 0.5f, tough ? 0.2f : 0.9f);
        s.run(0.3f);
        s.playerEvent(EventType::Punch, i, 0.7f);
        s.run(0.4f);
        Action a = s.P(i).action;
        if (tough) {
            CHECK_MSG(a == Action::Fight, "costaud : %s", actionName(a));
            s.run(3.f);
            CHECK(s.h.ai.stats.punchesThrown > 0);
        } else {
            CHECK_MSG(isFearful(a) || a == Action::HandsUp, "timide : %s", actionName(a));
        }
    }
}

TEST(decision_temoin_appelle_la_police) {
    Stage s;
    int victim = s.ped(s.b + Vec2(1.f, 0), 0.5f, 0.1f);
    int w = s.ped(s.a, 0.6f, 0.1f, 0.95f, 0.3f);
    s.run(0.05f);
    s.playerEvent(EventType::Punch, victim, 0.6f);
    s.run(20.f);
    CHECK_MSG(s.h.ai.stats.policeCalls > 0, "%s", s.h.ai.explainPed(w).c_str());
    bool fromWitness = false;
    for (const PoliceReport& r : s.h.ai.policeReports()) fromWitness = fromWitness || r.witness == s.P(w).id;
    CHECK(fromWitness);
    CHECK(s.P(w).mind.witness.reported);
}

TEST(decision_aide_un_blesse) {
    Stage s;
    s.h.world->playerMut().position = lift(s.a + Vec2(400, 400)); // Luca loin
    int victim = s.ped(s.b, 0.5f, 0.1f);
    int helper = s.ped(s.b + (s.a - s.b) * 0.5f, 0.8f, 0.1f, 0.95f, 0.2f);
    s.h.ai.pedsMut()[size_t(helper)].heading = headingOf(s.b - s.P(helper).pos);
    s.run(0.3f);
    GameEvent hit;
    hit.type = EventType::VehicleHit;
    hit.source = kNoEntity;
    hit.target = s.P(victim).id;
    hit.position = lift(s.b);
    hit.strength = 1.f;
    s.h.ai.pushEvent(hit);
    s.run(1.f);
    bool helped = false;
    for (int k = 0; k < 30 && !helped; ++k) {
        s.run(0.5f);
        helped = s.P(helper).action == Action::HelpVictim;
    }
    CHECK_MSG(helped, "%s", s.h.ai.explainPed(helper).c_str());
    s.run(6.f);
    CHECK_MSG(dist(s.P(helper).pos, s.P(victim).pos) < 3.f, "%.1f m %s", dist(s.P(helper).pos, s.P(victim).pos), s.h.ai.explainPed(helper).c_str());
}

TEST(decision_pas_d_hesitation) {
    Stage s;
    int i = s.ped(s.a, 0.5f, 0.3f);
    int changes = 0;
    Action last = s.P(i).action;
    // Peur qui oscille autour du seuil de fuite pendant 20 s.
    for (int f = 0; f < 20 * 30; ++f) {
        PedAgent& p = s.h.ai.pedsMut()[size_t(i)];
        p.mind.emo.fear = (f / 3) % 2 ? 0.56f : 0.44f;
        p.mind.remember(MemKind::Gunfire, kNoEntity, s.b, s.h.ai.time(), 1.f, MemHeard, 0.6f);
        s.h.step(1.f / 30.f, false);
        if (s.P(i).action != last) { ++changes; last = s.P(i).action; }
    }
    std::printf("  %d changements d'action en 20 s\n", changes);
    CHECK(changes <= 4);
}
