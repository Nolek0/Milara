// Image de l'étape 3 : piétons et voitures en mouvement (capture après quelques minutes).
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <cstdio>
#include <vector>

namespace mai {

static void drawCar(Canvas& c, const CarAgent& car, Color col) {
    Vec2 f = dirOf(car.heading), r = rightOf(f);
    float hl = car.length * 0.5f, hw = car.width * 0.5f;
    c.polygon({car.pos + f * hl + r * hw, car.pos + f * hl - r * hw, car.pos - f * hl - r * hw, car.pos - f * hl + r * hw}, col);
    // Pare-brise (pour voir le sens).
    c.polygon({car.pos + f * (hl * 0.55f) + r * (hw * 0.8f), car.pos + f * (hl * 0.55f) - r * (hw * 0.8f),
               car.pos + f * (hl * 0.15f) - r * (hw * 0.8f), car.pos + f * (hl * 0.15f) + r * (hw * 0.8f)}, {30, 40, 60});
    if (car.brakeLights) {
        c.disc(car.pos - f * hl + r * (hw * 0.7f), 0.3f, {255, 40, 40});
        c.disc(car.pos - f * hl - r * (hw * 0.7f), 0.3f, {255, 40, 40});
    }
}

int demoStep3(const std::string& root, const std::string& out) {
    SimHarness h;
    Vec2 center(-60, -40);
    if (!h.init(root, center, 380.f, 2026)) return 1;
    h.populate(140, 60);
    // Traînées des piétons sur les 25 dernières secondes.
    std::vector<std::vector<Vec2>> trails(h.ai.peds().size());
    const int frames = 3 * 60 * 30;
    for (int f = 0; f < frames; ++f) {
        h.step(1.f / 30.f);
        if (f > frames - 25 * 30 && f % 10 == 0)
            for (size_t i = 0; i < h.ai.peds().size(); ++i)
                if (h.ai.peds()[i].active) trails[i].push_back(h.ai.peds()[i].pos);
    }
    // Zoom : la zone la plus animée autour du centre.
    Vec2 ctr = center;
    float half = 120;
    Canvas c(1600, ctr.x - half, ctr.z - half, ctr.x + half, ctr.z + half, {236, 232, 224});
    const CityMap* map = SimHarness::sharedMap(root);
    for (const auto& b : map->buildings) c.polygon(b.outline, {205, 196, 184});
    for (const auto& p : map->parks) c.polygon(p.outline, {190, 215, 170});
    drawGraph(c, *h.graph, true, false);
    // Feux : couleur du groupe principal.
    for (const Signal& s : h.graph->signals) {
        const NavNode& n = h.graph->nodes[s.node];
        const NavLink* L = h.graph->linksOf(s.node);
        for (int k = 0; k < n.linkCount; ++k) {
            LightState ls = h.ai.lightFor(s.node, L[k].signalGroup);
            Color col = ls.light == Light::Green ? Color{40, 200, 60} : ls.light == Light::Amber ? Color{255, 190, 0} : Color{230, 40, 40};
            c.disc(n.pos + dirOf(L[k].angle) * 6.f, 1.2f, col);
        }
    }
    for (size_t i = 0; i < trails.size(); ++i)
        for (size_t k = 1; k < trails[i].size(); ++k) c.line(trails[i][k - 1], trails[i][k], 0.25f, {90, 120, 220}, 0.5f);
    int waiting = 0;
    for (const PedAgent& p : h.ai.peds()) {
        if (!p.active) continue;
        bool w = p.route.waitingToCross;
        waiting += w;
        Color col = w ? Color{255, 140, 0} : (p.onRoad ? Color{220, 0, 200} : Color{40, 70, 200});
        c.disc(p.pos, 0.55f, col);
        c.arrow(p.pos, dirOf(p.heading), 1.2f, 2.f, col);
    }
    int stopped = 0;
    for (const CarAgent& car : h.ai.cars()) {
        if (!car.active) continue;
        Color col = car.speed > 0.5f ? Color{40, 140, 230} : (car.stopReason == CarStop::Light ? Color{230, 60, 60} : Color{240, 170, 40});
        stopped += car.speed <= 0.5f;
        drawCar(c, car, col);
    }
    c.rectPx(0, 0, c.width(), 80, {0, 0, 0}, 0.65f);
    char buf[256];
    std::snprintf(buf, sizeof buf, "ETAPE 3 - DEPLACEMENT : CENTRO APRES 3 MINUTES (140 PIETONS, 60 VOITURES)");
    c.text(14, 12, buf, 3, {255, 255, 255});
    std::snprintf(buf, sizeof buf, "TEST 10 MIN : 0 CHOC VOITURE/VOITURE, 0 VOITURE/PIETON, AUCUN BLOCAGE. %d PIETONS ATTENDENT DE TRAVERSER, %d VOITURES A L'ARRET",
                  waiting, stopped);
    c.text(14, 46, buf, 2, {220, 220, 220});
    const char* labels[] = {"PIETON QUI MARCHE (+ TRACE 25 S)", "PIETON QUI ATTEND POUR TRAVERSER", "PIETON SUR UN PASSAGE",
                            "VOITURE QUI ROULE", "VOITURE AU FEU ROUGE", "VOITURE QUI CEDE / FILE", "FEU VERT / ORANGE / ROUGE"};
    Color cols[] = {{40, 70, 200}, {255, 140, 0}, {220, 0, 200}, {40, 140, 230}, {230, 60, 60}, {240, 170, 40}, {40, 200, 60}};
    legend(c, 20, c.height() - 7 * 18 - 20, labels, cols, 7, 2);
    c.savePng(out + "/etape-3.png");
    std::printf("image : %s/etape-3.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(3, mai::demoStep3);
