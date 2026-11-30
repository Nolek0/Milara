// Image de l'étape 4 : perception. Luca tire un coup de feu dans une rue animée de Centro.
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>

namespace mai {

int demoStep4(const std::string& root, const std::string& out) {
    SimHarness h;
    Vec2 center(-60, -40);
    if (!h.init(root, center, 110.f, 404)) return 1;
    h.clock.setTime(0, 21.5);
    h.populate(200, 20);
    for (int f = 0; f < 20 * 30; ++f) h.step(1.f / 30.f);
    // Luca au milieu d'une rue, arme sortie : il tire en l'air.
    uint32_t e = h.graph->nearestEdge(center, 60.f, EdgeCars);
    Vec2 dir;
    Vec2 lp = h.graph->pointAt(e, h.graph->edges[e].length * 0.5f, &dir);
    PlayerState& pl = h.world->playerMut();
    pl.position = lift(lp);
    pl.heading = headingOf(dir);
    pl.weaponDrawn = true;
    pl.weapon = WeaponClass::Pistol;
    h.step(1.f / 30.f);
    GameEvent shot;
    shot.type = EventType::Gunshot;
    shot.source = kPlayerId;
    shot.position = pl.position;
    shot.weapon = WeaponClass::Pistol;
    h.ai.pushEvent(shot);
    for (int f = 0; f < 12; ++f) h.step(1.f / 30.f, false);

    float half = 120;
    Canvas c(1600, lp.x - half, lp.z - half, lp.x + half, lp.z + half, {20, 22, 30});
    h.world->drawMap(c, true);
    // Rayon où l'on entend le tir (130 m), étouffé derrière les immeubles.
    c.ring(lp, h.ai.config().perception.hearing[int(EventType::Gunshot)], 3, {255, 200, 60}, 0.8f);
    int saw = 0, heard = 0, none = 0;
    int cones = 0;
    for (const PedAgent& p : h.ai.peds()) {
        if (!p.active) continue;
        const PedMind& m = p.mind;
        bool s = false, hd = false;
        for (const MemoryRecord& r : m.mem) {
            if (r.kind == MemKind::Gunfire && (r.flags & MemSeen)) s = true;
            if (r.kind == MemKind::Gunfire && (r.flags & MemHeard)) hd = true;
            if (r.kind == MemKind::Player && (r.flags & MemCrime)) s = true;
        }
        Color col = s ? Color{255, 50, 50} : hd ? Color{255, 160, 40} : Color{120, 120, 140};
        if (s) ++saw; else if (hd) ++heard; else ++none;
        // Quelques cônes de vue près de Luca.
        if (dist(p.pos, lp) < 45 && cones < 10 && (cones % 2 == 0 || s)) {
            c.cone(p.pos, p.heading, 60.f * kPi / 180.f, 14.f, s ? Color{255, 80, 80} : Color{160, 160, 200}, 0.18f);
            ++cones;
        }
        // Ce que le PNJ croit : position estimée du tir.
        for (const MemoryRecord& r : m.mem)
            if (r.kind == MemKind::Gunfire && !(r.flags & MemSeen) && dist(p.pos, lp) < 120) c.line(p.pos, r.pos, 0.2f, {255, 160, 40}, 0.25f);
        c.disc(p.pos, 1.3f, col);
        c.disc(p.pos, 0.6f + 1.4f * m.emo.fear, col, 0.35f);
    }
    c.disc(lp, 2.5f, {255, 255, 255});
    c.ring(lp, 4.f, 2, {255, 255, 255});
    c.rectPx(0, 0, c.width(), 80, {0, 0, 0}, 0.7f);
    char buf[256];
    std::snprintf(buf, sizeof buf, "ETAPE 4 - PERCEPTION : LUCA TIRE UN COUP DE FEU A 21H30 (0,4 S APRES)");
    c.text(14, 12, buf, 3, {255, 255, 255});
    std::snprintf(buf, sizeof buf, "%d ONT VU LE TIREUR, %d L'ONT SEULEMENT ENTENDU (POSITION APPROXIMATIVE, TRAITS), %d N'ONT RIEN PERCU (TROP LOIN OU DERRIERE DES MURS)",
                  saw, heard, none);
    c.text(14, 46, buf, 2, {220, 220, 220});
    const char* labels[] = {"A VU LUCA TIRER (TEMOIN)", "A ENTENDU LE TIR", "N'A RIEN PERCU", "HALO = NIVEAU DE PEUR",
                            "CONE DE VUE", "PORTEE DU SON (130 M)"};
    Color cols[] = {{255, 50, 50}, {255, 160, 40}, {120, 120, 140}, {255, 120, 120}, {160, 160, 200}, {255, 200, 60}};
    legend(c, 20, c.height() - 6 * 18 - 20, labels, cols, 6, 2);
    c.savePng(out + "/etape-4.png");
    std::printf("image : %s/etape-4.png (vu %d, entendu %d, rien %d)\n", out.c_str(), saw, heard, none);
    return 0;
}

} // namespace mai

MAI_DEMO(4, mai::demoStep4);
