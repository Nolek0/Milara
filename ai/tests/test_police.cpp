#include "test.h"
#include "sim_harness.h"
#include <cmath>

using namespace mai;

namespace {
struct Scene {
    SimHarness h;
    Scene(uint64_t seed = 5) {
        h.init(mai_test::repoRoot(), {578, -446}, 380.f, seed);
        h.clock.setTime(0, 14.0);
    }
    void run(float s) { for (int f = 0; f < int(s * 30); ++f) h.step(1.f / 30.f, false); }
    Vec2 street(float along = 0.5f) {
        uint32_t e = h.graph->nearestEdge(h.center, 80.f, EdgeCars | EdgeSidewalks);
        return h.graph->pointAt(e, h.graph->edges[e].length * along);
    }
};
// Un carrefour entouré de coins d'immeubles (là où l'on peut se mettre à couvert).
Vec2 openSpot(SimHarness& h) {
    int best = -1;
    Vec2 out = h.center;
    const NavGraph& g = *h.graph;
    for (uint32_t n = 0; n < g.nodes.size(); ++n) {
        const NavNode& nd = g.nodes[n];
        if (nd.carLinks < 4 || dist(nd.pos, h.center) > 350) continue;
        int count = 0;
        for (const CoverPoint& c : g.covers) count += distSq(c.pos, nd.pos) < 30.f * 30.f;
        if (count > best) { best = count; out = nd.pos; }
    }
    return out;
}
} // namespace

TEST(police_temoin_etoile_et_arrestation) {
    Scene s;
    Vec2 a = s.street(0.3f);
    PlayerState& pl = s.h.world->playerMut();
    pl.position = lift(a);
    pl.outfitId = 3;
    // Des témoins tournés vers Luca.
    for (int k = 0; k < 6; ++k) {
        int w = s.h.ai.spawnPed(a + dirOf(float(k)) * 10.f);
        s.h.ai.pedsMut()[size_t(w)].heading = headingOf(a - s.h.ai.peds()[size_t(w)].pos);
        s.h.ai.pedsMut()[size_t(w)].mind.pers.civic = 0.9f;
        s.h.ai.forceAction(w, Action::Idle);
    }
    int victim = s.h.ai.spawnPed(a + Vec2(1, 0));
    s.run(0.1f);
    GameEvent punch;
    punch.type = EventType::Punch;
    punch.source = kPlayerId;
    punch.target = s.h.ai.peds()[size_t(victim)].id;
    punch.position = lift(a);
    s.h.ai.pushEvent(punch);
    s.run(15.f);
    CHECK_MSG(s.h.ai.wanted().level >= 1, "niveau %d", s.h.ai.wanted().level);
    CHECK(s.h.ai.wanted().knowOutfit && s.h.ai.wanted().outfit == 3);
    // La police arrive en voiture puis à pied ; Luca ne bouge pas : arrestation.
    bool arrested = false;
    for (int k = 0; k < 90 && !arrested; ++k) {
        s.run(1.f);
        arrested = s.h.ai.wanted().arrested;
    }
    std::printf("  voitures de police envoyees : %llu, arrestations : %llu\n", (unsigned long long)s.h.ai.stats.policeCars,
                (unsigned long long)s.h.ai.stats.arrests);
    CHECK(s.h.ai.stats.policeCars >= 1);
    CHECK(arrested);
    if (!arrested) {
        std::printf("  niveau %d, vu %d, lkp a %.0f m de Luca\n", s.h.ai.wanted().level, int(s.h.ai.wanted().seenNow), dist(s.h.ai.wanted().lkp, a));
        for (const PedAgent& p : s.h.ai.peds())
            if (p.active && p.combat.role == CombatRole::Cop)
                std::printf("  policier %s, siege %d, a %.1f m, arrestation %.1f s\n", combatActionName(p.combat.act), p.carSeat, dist(p.pos, a), p.combat.arrestTime);
    }
    GameEvent out[256];
    int n = s.h.ai.drainOutgoing(out, 256);
    bool sent = false;
    for (int k = 0; k < n; ++k) sent = sent || (out[k].type == EventType::Custom && out[k].custom == 1);
    CHECK(sent);
}

TEST(police_semer_et_barrages) {
    Scene s;
    PlayerState& pl = s.h.world->playerMut();
    Vec2 a = s.street(0.5f);
    pl.position = lift(a);
    pl.outfitId = 4;
    s.h.ai.setWantedLevel(3);
    s.run(6.f);
    int roadblocks = 0;
    for (const Roadblock& r : s.h.ai.roadblocks()) roadblocks += r.active;
    CHECK_MSG(roadblocks >= 1, "%d barrages", roadblocks);
    CHECK(s.h.ai.wanted().level == 3);
    // Luca file loin, hors de vue : la zone de recherche grandit, puis il est semé.
    pl.position = lift(a + Vec2(1500, 900));
    s.run(10.f);
    CHECK(s.h.ai.wanted().searchRadius > 30.f);
    for (int k = 0; k < 13 && s.h.ai.wanted().level > 0; ++k) {
        s.run(10.f);
        std::printf("  +%ds : niveau %d, recherche %.0f m, fouille depuis %.0f s\n", 10 * (k + 1), s.h.ai.wanted().level,
                    s.h.ai.wanted().searchRadius, s.h.ai.wanted().searchTime);
    }
    CHECK_MSG(s.h.ai.wanted().level == 0, "niveau %d", s.h.ai.wanted().level);
    CHECK(s.h.ai.stats.evaded == 1);
}

TEST(police_changer_de_tenue) {
    for (int changed = 0; changed < 2; ++changed) {
        Scene s;
        PlayerState& pl = s.h.world->playerMut();
        Vec2 a = s.street(0.5f);
        pl.position = lift(a + Vec2(900, 900));
        pl.outfitId = 5;
        s.h.ai.setWantedLevel(1);
        // Le signalement donne la tenue 5. Luca a disparu depuis un moment.
        s.h.ai.addCrime(EventType::Punch, a, false);
        s.run(8.f);
        // Un policier à pied, qui regarde vers Luca.
        int cop = s.h.ai.spawnCombatant(a, Faction::Police, CombatRole::Cop, WeaponClass::Pistol);
        s.h.ai.pedsMut()[size_t(cop)].heading = 0.f;
        // On force le signalement connu.
        const_cast<WantedState&>(s.h.ai.wanted()).knowOutfit = true;
        const_cast<WantedState&>(s.h.ai.wanted()).outfit = 5;
        pl.outfitId = changed ? 9 : 5;
        pl.position = lift(a + Vec2(12.f, 0.f));
        bool spotted = false;
        for (int f = 0; f < 60 && !spotted; ++f) {
            s.run(0.1f);
            spotted = s.h.ai.wanted().seenNow;
        }
        if (changed) CHECK_MSG(!spotted, "repere malgre la nouvelle tenue");
        else CHECK_MSG(spotted, "pas repere avec la meme tenue");
    }
}

TEST(combat_couverture_tirs_equitables) {
    Scene s;
    Vec2 c = openSpot(s.h);
    PlayerState& pl = s.h.world->playerMut();
    pl.position = lift(c);
    pl.weaponDrawn = true;
    s.h.ai.setRelation(Faction::Varrone, Faction::Player, -1.f);
    int sq = s.h.ai.createSquad(Faction::Varrone);
    for (int k = 0; k < 5; ++k) {
        Vec2 at = c + dirOf(0.4f + float(k) * 0.25f) * 22.f;
        uint32_t e = s.h.graph->nearestEdge(at, 30.f, EdgePeds);
        float along = 0;
        s.h.graph->nearestEdge(at, 30.f, EdgePeds, &along);
        int g = s.h.ai.spawnCombatant(s.h.graph->pointAt(e, along), Faction::Varrone, CombatRole::Gangster, WeaponClass::Pistol, sq);
        s.h.ai.pedsMut()[size_t(g)].heading = headingOf(c - at);
        s.h.ai.pedsMut()[size_t(g)].mind.playerAwareness = 1.f;
    }
    // Une rue normale : quelques voitures garées.
    for (int k = 0; k < 4; ++k) {
        float along;
        uint32_t e = s.h.graph->nearestEdge(c + dirOf(0.3f + float(k) * 0.4f) * 15.f, 30.f, EdgeCars, &along);
        int car = s.h.ai.spawnCar(e, along, true, 0);
        if (car >= 0) s.h.ai.carsMut()[size_t(car)].parked = true;
    }
    int inCover = 0;
    uint64_t maxShooters = 0;
    for (int f = 0; f < 25 * 30; ++f) {
        s.h.step(1.f / 30.f, false);
        int shooting = 0;
        for (const PedAgent& p : s.h.ai.peds()) shooting += p.active && p.combat.token;
        maxShooters = std::max<uint64_t>(maxShooters, uint64_t(shooting));
    }
    for (const PedAgent& p : s.h.ai.peds()) inCover += p.active && p.combat.inCover;
    const auto& st = s.h.ai.stats;
    double rate = st.shotsAtPlayer ? double(st.hitsOnPlayer) / double(st.shotsAtPlayer) : 0;
    std::printf("  a couvert %d/5, tireurs simultanes max %llu, tirs %llu, touches %llu (%.0f%%), contournements %llu\n", inCover,
                (unsigned long long)maxShooters, (unsigned long long)st.shotsAtPlayer, (unsigned long long)st.hitsOnPlayer, rate * 100,
                (unsigned long long)st.flanks);
    CHECK(inCover >= 2);
    CHECK(maxShooters <= 2);               // jamais plus de 2 tireurs à la fois (réglage des clans)
    CHECK(st.shotsAtPlayer > 10);
    CHECK(rate > 0.05 && rate < 0.6);      // ni injouable, ni inoffensif
    // Les couvertures choisies cachent vraiment du joueur.
    int hidden = 0, checked = 0;
    for (const PedAgent& p : s.h.ai.peds()) {
        if (!p.active || !p.combat.inCover || p.combat.cover < 0) continue;
        ++checked;
        hidden += s.h.world->raycast(lift(c, 1.3f), lift(s.h.graph->covers[size_t(p.combat.cover)].pos, 0.9f)).blocked;
    }
    CHECK(hidden == checked);
}

TEST(combat_pas_de_balle_dans_le_dos) {
    Scene s;
    Vec2 c = openSpot(s.h);
    PlayerState& pl = s.h.world->playerMut();
    pl.position = lift(c);
    s.h.ai.setRelation(Faction::Carvelli, Faction::Player, -1.f);
    // Deux tireurs derrière Luca (hors de l'écran), deux devant.
    int sq = s.h.ai.createSquad(Faction::Carvelli);
    for (int k = 0; k < 4; ++k) {
        float ang = pl.heading + (k < 2 ? kPi : 0.f) + (k % 2 ? 0.2f : -0.2f);
        Vec2 at = c + dirOf(ang) * 14.f;
        float along;
        uint32_t e = s.h.graph->nearestEdge(at, 25.f, EdgePeds, &along);
        int g = s.h.ai.spawnCombatant(s.h.graph->pointAt(e, along), Faction::Carvelli, CombatRole::Gangster, WeaponClass::Pistol, sq);
        s.h.ai.pedsMut()[size_t(g)].mind.playerAwareness = 1.f;
        s.h.ai.pedsMut()[size_t(g)].heading = headingOf(c - at);
    }
    s.run(30.f);
    const auto& st = s.h.ai.stats;
    std::printf("  touches %llu dont %llu par un tireur hors ecran\n", (unsigned long long)st.hitsOnPlayer, (unsigned long long)st.offscreenHits);
    CHECK(st.hitsOnPlayer > 0);
    CHECK(st.offscreenHits * 3 <= st.hitsOnPlayer);
}

TEST(guerre_des_clans) {
    Scene s;
    Vec2 c = openSpot(s.h);
    s.h.world->playerMut().position = lift(c + Vec2(400, 400));
    s.h.ai.setRelation(Faction::Ferrante, Faction::Varrone, -1.f);
    int fa = s.h.ai.createSquad(Faction::Ferrante), va = s.h.ai.createSquad(Faction::Varrone);
    for (int k = 0; k < 4; ++k) {
        for (int side = 0; side < 2; ++side) {
            Vec2 at = c + Vec2(side ? 15.f : -15.f, float(k) * 2.f - 3.f);
            float along;
            uint32_t e = s.h.graph->nearestEdge(at, 25.f, EdgePeds, &along);
            int g = s.h.ai.spawnCombatant(s.h.graph->pointAt(e, along), side ? Faction::Varrone : Faction::Ferrante, CombatRole::Gangster,
                                          WeaponClass::Pistol, side ? va : fa);
            s.h.ai.pedsMut()[size_t(g)].heading = side ? kPi : 0.f;
        }
    }
    s.run(45.f);
    int down = 0, retreat = 0;
    for (const PedAgent& p : s.h.ai.peds()) {
        down += p.active && p.mind.health <= 0.12f;
        retreat += p.active && (p.combat.act == CombatAction::Retreat || p.combat.act == CombatAction::Surrender);
    }
    std::printf("  tirs %llu, touches %llu, a terre %d, en repli %d\n", (unsigned long long)s.h.ai.stats.shots,
                (unsigned long long)s.h.ai.stats.hits, down, retreat);
    CHECK(s.h.ai.stats.shots > 20);
    CHECK(down + retreat > 0);
}

TEST(allie_suit_et_defend_luca) {
    Scene s;
    Vec2 c = openSpot(s.h);
    PlayerState& pl = s.h.world->playerMut();
    pl.position = lift(c);
    int ally = s.h.ai.spawnCombatant(c + Vec2(30, 0), Faction::Player, CombatRole::Ally, WeaponClass::Pistol);
    s.run(15.f);
    CHECK_MSG(dist(s.h.ai.peds()[size_t(ally)].pos, c) < 8.f, "%.1f m", dist(s.h.ai.peds()[size_t(ally)].pos, c));
    // Un ennemi apparaît : l'allié se bat.
    s.h.ai.setRelation(Faction::Carvelli, Faction::Player, -1.f);
    int enemy = s.h.ai.spawnCombatant(c + dirOf(pl.heading) * 16.f, Faction::Carvelli, CombatRole::Gangster, WeaponClass::Pistol);
    (void)enemy;
    s.run(6.f);
    CombatAction a = s.h.ai.peds()[size_t(ally)].combat.act;
    CHECK_MSG(a != CombatAction::Follow && s.h.ai.peds()[size_t(ally)].combat.target != kNoEntity, "%s", combatActionName(a));
}
