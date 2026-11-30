// Image de l'étape 6 : le même quartier à 8h, 13h, 19h et 23h (emplois du temps, densité, groupes).
#include "demo_registry.h"
#include "graph_draw.h"
#include "milara_ai/json.h"
#include "sim_harness.h"
#include <cstdio>

namespace mai {

static Color activityColor(const std::string& n) {
    if (n == "travail" || n == "ecole") return {60, 120, 230};
    if (n == "maison" || n == "hotel") return {140, 140, 150};
    if (n == "cafe" || n == "dejeuner" || n == "terrasse") return {230, 140, 40};
    if (n == "course" || n == "devant_boutique") return {80, 200, 230};
    if (n == "bar" || n == "fete") return {220, 40, 200};
    if (n == "balade" || n == "marche" || n == "banc" || n == "visite") return {60, 190, 80};
    if (n == "livraison") return {240, 220, 40};
    if (n == "jogging") return {255, 255, 255};
    if (n == "vente") return {160, 100, 40};
    if (n == "deal") return {255, 30, 30};
    return {200, 200, 200};
}

int demoStep6(const std::string& root, const std::string& out) {
    SimHarness h;
    Vec2 center(-60, -40);
    if (!h.init(root, center, 900.f, 606)) return 1;
    std::string err;
    Json pj = Json::loadFile(root + "/assets/ai/population.json", &err);
    AiConfig cfg = h.ai.config();
    loadPopulationSettings(pj, cfg.population);
    cfg.population.enabled = true;
    h.ai.init(h.graph, h.world, cfg);
    PlayerState& pl = h.world->playerMut();
    pl.position = lift(center);
    const double hours[4] = {8.0, 13.0, 19.0, 23.0};
    const int panel = 760;
    Canvas big(panel * 2 + 30, 0, 0, float(panel * 2 + 30), float(panel * 2 + 140), {15, 15, 20});
    big.text(16, 14, "ETAPE 6 - VIE EN VILLE : LE MEME QUARTIER A 8H, 13H, 19H ET 23H", 4, {255, 255, 255});
    big.text(16, 52, "CHAQUE PASSANT SUIT L'EMPLOI DU TEMPS DE SON TYPE (EMPLOYE, ETUDIANT, RETRAITE, TOURISTE, LIVREUR, JOGGEUR, FETARD, DEALER...)", 2, {210, 210, 210});
    big.text(16, 72, "TRAITS = GROUPES ET COUPLES. CERCLE BLANC = LUCA. LES PASSANTS APPARAISSENT ET DISPARAISSENT HORS DE LA CAMERA.", 2, {210, 210, 210});
    for (int k = 0; k < 4; ++k) {
        // On laisse la ville vivre 3 minutes à cette heure avant la photo.
        h.clock.setTime(0, hours[k] - 0.1);
        for (int f = 0; f < 3 * 60 * 30; ++f) {
            pl.heading += 0.002f;
            h.step(1.f / 30.f, false);
        }
        float half = 110;
        bool night = hours[k] >= 21.0;
        Canvas c(panel, center.x - half, center.z - half, center.x + half, center.z + half, night ? Color{12, 14, 22} : Color{236, 232, 224});
        h.world->drawMap(c, night);
        int counts = 0;
        const auto& acts = h.ai.config().population.activities;
        for (const PedAgent& p : h.ai.peds()) {
            if (!p.active) continue;
            ++counts;
            if (p.leader >= 0) c.line(p.pos, h.ai.peds()[size_t(p.leader)].pos, 0.4f, {255, 120, 220}, 0.8f);
        }
        for (const PedAgent& p : h.ai.peds()) {
            if (!p.active) continue;
            Color col = p.activity >= 0 ? activityColor(acts[size_t(p.activity)].name) : Color{200, 200, 200};
            c.disc(p.pos, 1.6f, night ? Color{0, 0, 0} : Color{30, 30, 30});
            c.disc(p.pos, 1.25f, col);
        }
        for (const CarAgent& car : h.ai.cars()) {
            if (!car.active) continue;
            Vec2 f = dirOf(car.heading), r = rightOf(f);
            c.polygon({car.pos + f * 2.25f + r * 0.92f, car.pos + f * 2.25f - r * 0.92f, car.pos - f * 2.25f - r * 0.92f,
                       car.pos - f * 2.25f + r * 0.92f}, night ? Color{230, 230, 120} : Color{70, 70, 80});
        }
        c.ring(flat(pl.position), 4.f, 3, night ? Color{255, 255, 255} : Color{0, 0, 0});
        char buf[96];
        std::snprintf(buf, sizeof buf, "%02dH00 - %d PASSANTS, %d VOITURES", int(hours[k]), counts, h.ai.activeCarCount());
        c.rectPx(0, 0, c.width(), 40, {0, 0, 0}, 0.6f);
        c.text(12, 10, buf, 3, {255, 255, 255});
        big.blit(c, 10 + (k % 2) * (panel + 10), 100 + (k / 2) * (panel + 10));
    }
    const char* labels[] = {"TRAVAIL / ECOLE", "MAISON / HOTEL", "CAFE / DEJEUNER / TERRASSE", "COURSES / DEVANT SA BOUTIQUE",
                            "BAR / FETE", "BALADE / BANC / VISITE", "LIVRAISON", "JOGGING", "VENTE DE RUE", "DEAL (NUIT)"};
    Color cols[] = {{60, 120, 230}, {140, 140, 150}, {230, 140, 40}, {80, 200, 230}, {220, 40, 200},
                    {60, 190, 80}, {240, 220, 40}, {255, 255, 255}, {160, 100, 40}, {255, 30, 30}};
    legend(big, 26, 100 + 2 * panel - 10 * 18 - 10, labels, cols, 10, 2);
    big.savePng(out + "/etape-6.png");
    std::printf("image : %s/etape-6.png\n", out.c_str());
    return 0;
}

} // namespace mai

MAI_DEMO(6, mai::demoStep6);
