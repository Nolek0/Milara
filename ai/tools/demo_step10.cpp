// Image de l'étape 10 : rapport de performances (test de charge) et rejeu.
#include "demo_registry.h"
#include "graph_draw.h"
#include "sim_harness.h"
#include <algorithm>
#include <cstdio>
#include <vector>

namespace mai {

int demoStep10(const std::string& root, const std::string& out) {
    SimHarness h;
    if (!h.init(root, {578, -446}, 300.f, 99, 256, 160)) return 1;
    h.populate(256, 140);
    h.ai.setRelation(Faction::Varrone, Faction::Player, -1.f);
    for (int k = 0; k < 6; ++k) {
        float along;
        uint32_t e = h.graph->nearestEdge(h.center + dirOf(float(k)) * 20.f, 30.f, EdgePeds, &along);
        int g = h.ai.spawnCombatant(h.graph->pointAt(e, along), Faction::Varrone, CombatRole::Gangster, WeaponClass::Pistol);
        if (g >= 0) h.ai.pedsMut()[size_t(g)].mind.playerAwareness = 1.f;
    }
    h.world->playerMut().position = lift(h.center);
    h.world->playerMut().weaponDrawn = true;
    std::vector<double> frameMs;
    for (int f = 0; f < 60 * 30; ++f) {
        h.step(1.f / 30.f);
        if (f > 30) frameMs.push_back(h.ai.profiler().stat(AiSystem::Total).msFrame);
    }
    const Profiler& p = h.ai.profiler();
    const double kSwitch = 10.0; // un cœur Cortex-A57 ~10 fois plus lent que le Mac (estimation prudente)
    std::vector<double> sorted = frameMs;
    std::sort(sorted.begin(), sorted.end());
    double p99 = sorted[size_t(double(sorted.size()) * 0.99)];
    double worst = sorted.back();
    size_t mem = h.ai.memoryBytes() + h.graph->memoryBytes();

    Canvas c(1500, 0, 0, 1500, 900, {18, 18, 26});
    c.text(20, 16, "ETAPE 10 - OUTILS : RAPPORT DE PERFORMANCES", 4, {255, 255, 255});
    char buf[256];
    std::snprintf(buf, sizeof buf, "TEST DE CHARGE : %d PIETONS + %d VOITURES + UNE FUSILLADE, 60 SECONDES (1800 IMAGES)", h.ai.activeCount(),
                  h.ai.activeCarCount());
    c.text(20, 60, buf, 2, {210, 210, 210});
    // Barres : temps moyen par système, estimé sur Switch.
    int x0 = 330, y0 = 120, barH = 34, maxW = 1100;
    double scaleMs = 1.6; // largeur pleine = 1,6 ms Switch
    auto bar = [&](int row, const char* name, double ms, Color col) {
        int y = y0 + row * (barH + 12);
        c.text(20, y + 10, name, 2, {230, 230, 230});
        int w = int(std::min(1.0, ms / scaleMs) * maxW);
        c.rectPx(x0, y, x0 + std::max(w, 2), y + barH, col);
        std::snprintf(buf, sizeof buf, "%.3f MS", ms);
        c.text(x0 + std::max(w, 2) + 10, y + 10, buf, 2, {230, 230, 230});
    };
    int row = 0;
    const AiSystem order[] = {AiSystem::CarMovement, AiSystem::PedMovement, AiSystem::Perception, AiSystem::Pathfinding,
                              AiSystem::Police, AiSystem::Population};
    const char* names[] = {"VOITURES", "PIETONS", "PERCEPTION+DECISIONS", "CHEMINS", "POLICE+COMBAT", "POPULATION"};
    for (int k = 0; k < 6; ++k) bar(row++, names[k], p.avgMs(order[k]) * kSwitch, {80, 150, 240});
    bar(row++, "TOTAL MOYEN", p.avgMs(AiSystem::Total) * kSwitch, {60, 200, 110});
    bar(row++, "TOTAL 99 %", p99 * kSwitch, {240, 180, 60});
    bar(row++, "PIRE IMAGE", worst * kSwitch, {240, 110, 60});
    // Lignes de budget.
    int yTop = y0 - 10, yBot = y0 + row * (barH + 12);
    int xb15 = x0 + int(1.5 / scaleMs * maxW);
    c.rectPx(xb15, yTop, xb15 + 3, yBot, {255, 60, 60});
    c.text(xb15 - 150, yBot + 8, "BUDGET MOYEN 1,5 MS", 2, {255, 90, 90});
    std::snprintf(buf, sizeof buf, "TEMPS ESTIMES SUR SWITCH (TEMPS MAC X%.0f). BUDGET : 1,5 MS EN MOYENNE, 3 MS AU PIRE (HORS ECHELLE).", kSwitch);
    c.text(20, yBot + 40, buf, 2, {200, 200, 200});
    std::snprintf(buf, sizeof buf, "MEMOIRE : %.1f MO (GRAPHE %.1f MO + IA %.1f MO) POUR UN BUDGET DE 24 MO", double(mem) / 1048576.0,
                  double(h.graph->memoryBytes()) / 1048576.0, double(h.ai.memoryBytes()) / 1048576.0);
    c.text(20, yBot + 66, buf, 2, {200, 200, 200});
    std::snprintf(buf, sizeof buf, "AUTRES OUTILS : REJEU EXACT D'UNE PARTIE (FICHIER .MAIR), EXPLICATION DE CHAQUE DECISION, 52 TESTS AUTOMATIQUES.");
    c.text(20, yBot + 92, buf, 2, {200, 200, 200});
    c.savePng(out + "/etape-10.png");
    // Rapport texte.
    FILE* f = std::fopen((out + "/rapport-performances.txt").c_str(), "w");
    if (f) {
        std::fprintf(f, "Rapport de performances de l'IA (test de charge)\n%d pietons, %d voitures, 60 s\n", h.ai.activeCount(), h.ai.activeCarCount());
        for (int s = 0; s <= int(AiSystem::Total); ++s)
            std::fprintf(f, "  %-12s moyenne %.4f ms (Mac), %.3f ms estimes Switch, ops %.0f\n", systemName(AiSystem(s)), p.avgMs(AiSystem(s)),
                         p.avgMs(AiSystem(s)) * kSwitch, p.avgOps(AiSystem(s)));
        std::fprintf(f, "  99e centile %.4f ms, pire %.4f ms (Mac)\n  memoire %.2f Mo\n", p99, worst, double(mem) / 1048576.0);
        std::fclose(f);
    }
    std::printf("image : %s/etape-10.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(10, mai::demoStep10);
