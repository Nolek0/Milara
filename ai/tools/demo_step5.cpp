// Image de l'étape 5 : décisions. Luca frappe un passant ; chacun choisit sa réaction.
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>
#include <sstream>

namespace mai {

Color actionColor(Action a) {
    switch (a) {
        case Action::Routine: return {150, 150, 165};
        case Action::Idle: return {120, 120, 130};
        case Action::Flee: return {255, 70, 60};
        case Action::Hide: return {200, 40, 120};
        case Action::Cower: return {150, 30, 200};
        case Action::HandsUp: return {255, 255, 255};
        case Action::CallPolice: return {60, 140, 255};
        case Action::Film: return {60, 230, 230};
        case Action::Investigate: return {255, 210, 60};
        case Action::Watch: return {230, 170, 90};
        case Action::Insult: return {255, 140, 0};
        case Action::Shove: return {255, 100, 0};
        case Action::Fight: return {255, 0, 0};
        case Action::HelpVictim: return {60, 220, 90};
        default: return {255, 255, 255};
    }
}

int demoStep5(const std::string& root, const std::string& out) {
    SimHarness h;
    Vec2 center(-60, -40);
    if (!h.init(root, center, 70.f, 505)) return 1;
    h.clock.setTime(0, 17.5);
    h.populate(90, 8);
    for (int f = 0; f < 15 * 30; ++f) h.step(1.f / 30.f);
    // Le passant le plus proche du centre se fait frapper par Luca.
    int victim = -1;
    float best = 1e9f;
    for (int i = 0; i < int(h.ai.peds().size()); ++i) {
        const PedAgent& p = h.ai.peds()[size_t(i)];
        if (p.active && dist(p.pos, center) < best) { best = dist(p.pos, center); victim = i; }
    }
    PedAgent& v = h.ai.pedsMut()[size_t(victim)];
    v.mind.pers.aggression = 0.9f;
    v.mind.pers.bravery = 0.85f;
    PlayerState& pl = h.world->playerMut();
    pl.position = lift(v.pos + dirOf(v.heading) * 1.0f);
    pl.heading = v.heading + kPi;
    h.step(1.f / 30.f);
    GameEvent punch;
    punch.type = EventType::Punch;
    punch.source = kPlayerId;
    punch.target = v.id;
    punch.position = lift(v.pos);
    h.ai.pushEvent(punch);
    for (int f = 0; f < 6 * 30; ++f) {
        h.step(1.f / 30.f, false);
        // Luca recule un peu (le jeu le ferait bouger).
        if (f < 60) pl.position = pl.position + lift(dirOf(pl.heading) * 0.02f);
    }

    Vec2 lp = flat(pl.position);
    float half = 45;
    int panel = 700;
    Canvas c(1500, lp.x - half, lp.z - half, lp.x + half, lp.z + half, {236, 232, 224});
    const CityMap* map = SimHarness::sharedMap(root);
    for (const auto& b : map->buildings) c.polygon(b.outline, {205, 196, 184});
    drawGraph(c, *h.graph, true, false);
    int counts[int(Action::Count)] = {};
    for (const PedAgent& p : h.ai.peds()) {
        if (!p.active) continue;
        counts[int(p.action)]++;
        Color col = actionColor(p.action);
        if (p.hasLookAt) c.line(p.pos, flat(p.lookAt), 0.12f, col, 0.5f);
        c.disc(p.pos, 0.7f, {20, 20, 20});
        c.disc(p.pos, 0.55f, col);
        c.arrow(p.pos, dirOf(p.heading), 1.1f, 2.f, {20, 20, 20});
    }
    c.disc(lp, 0.8f, {0, 0, 0});
    c.ring(lp, 1.4f, 3, {0, 0, 0});
    c.text(int(c.px(lp.x)) + 18, int(c.py(lp.z)) - 8, "LUCA", 3, {0, 0, 0});
    // Panneau d'explication à droite.
    Canvas full(1500 + panel, lp.x - half, lp.z - half, lp.x + half + 90 * float(panel) / 1500.f * (2 * half / 90.f), lp.z + half, {25, 25, 32});
    (void)full;
    c.rectPx(0, 0, c.width(), 70, {0, 0, 0}, 0.7f);
    c.text(14, 12, "ETAPE 5 - DECISION : LUCA VIENT DE FRAPPER UN PASSANT (6 S APRES)", 3, {255, 255, 255});
    c.text(14, 44, "CHAQUE PASSANT NOTE CHAQUE ACTION (EMOTIONS, CARACTERE, CE QU'IL A PERCU) ET CHOISIT LA MEILLEURE", 2, {220, 220, 220});
    const char* labels[int(Action::Count)];
    Color cols[int(Action::Count)];
    char lbuf[int(Action::Count)][64];
    int n = 0;
    static const char* fr[] = {"VIE NORMALE", "RESTE LA", "FUIT", "SE CACHE", "SE RECROQUEVILLE", "MAINS EN L'AIR",
                               "APPELLE LA POLICE", "FILME", "VA VOIR", "REGARDE", "INSULTE", "POUSSE", "SE BAT", "AIDE LE BLESSE"};
    for (int a = 0; a < int(Action::Count); ++a) {
        if (!counts[a]) continue;
        std::snprintf(lbuf[n], 64, "%s (%d)", fr[a], counts[a]);
        labels[n] = lbuf[n];
        cols[n] = actionColor(Action(a));
        ++n;
    }
    legend(c, 20, c.height() - n * 18 - 20, labels, cols, n, 2);
    c.savePng(out + "/etape-5-scene.png");
    // Explications : la victime et deux témoins.
    Canvas t(1500, 0, 0, 1500, 560, {25, 25, 32});
    int y = 14;
    t.text(14, y, "POURQUOI ? (EXPLICATION GENEREE PAR L'IA, MENU DE DEBUG)", 3, {255, 255, 255});
    y += 40;
    int shown = 0;
    for (int i = 0; i < int(h.ai.peds().size()) && shown < 3; ++i) {
        const PedAgent& p = h.ai.peds()[size_t(i)];
        if (!p.active) continue;
        bool pick = i == victim || (shown > 0 && p.action != Action::Routine && dist(p.pos, lp) < 30);
        if (!pick) continue;
        std::string ex = h.ai.explainPed(i);
        std::istringstream ss(ex);
        std::string line;
        Color col = actionColor(p.action);
        while (std::getline(ss, line)) {
            if (line.size() > 180) line = line.substr(0, 180);
            t.text(14, y, line, 2, col);
            y += 16;
        }
        y += 12;
        ++shown;
        if (i == victim) i = -1; // puis on cherche les témoins depuis le début
    }
    t.savePng(out + "/etape-5-pourquoi.png");
    std::printf("images : %s/etape-5-scene.png et etape-5-pourquoi.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(5, mai::demoStep5);
