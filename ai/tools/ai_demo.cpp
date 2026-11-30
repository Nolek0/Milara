// Milara — images vues du dessus de l'IA, une par étape.
// Usage : ai_demo <etape> [--root dossier_du_depot] [--out dossier_images]
#include "canvas.h"
#include "city_map.h"
#include "demo_world.h"
#include "milara_ai/clock.h"
#include "milara_ai/rng.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace mai;

int demoStep1(const std::string& root, const std::string& out);
int demoStep2(const std::string& root, const std::string& out);
int demoStep3(const std::string& root, const std::string& out);
int demoStep4(const std::string& root, const std::string& out);
int demoStep5(const std::string& root, const std::string& out);
int demoStep6(const std::string& root, const std::string& out);
int demoStep7(const std::string& root, const std::string& out);
int demoStep8(const std::string& root, const std::string& out);
int demoStep9(const std::string& root, const std::string& out);
int demoStep10(const std::string& root, const std::string& out);

int demoStep1(const std::string& root, const std::string& out) {
    CityMap map;
    std::string err;
    if (!map.load(root + "/data/ville.json", &err)) {
        std::printf("erreur : %s\n", err.c_str());
        return 1;
    }
    WorldClock clock(22.0);
    DemoWorld world(&map);
    world.setClock(&clock);
    PlayerState& p = world.playerMut();
    // Luca au milieu de la grande rue la plus proche du centre, dans le sens de la rue.
    float best = 1e9f;
    for (const auto& r : map.roads) {
        if (r.kind != "secondary") continue;
        for (size_t i = 0; i + 1 < r.pts.size(); ++i) {
            Vec2 m = lerp(r.pts[i], r.pts[i + 1], 0.5f);
            float d = length(m - Vec2(0, 0));
            if (d < best && dist(r.pts[i], r.pts[i + 1]) > 20) {
                best = d;
                p.position = lift(m);
                p.heading = headingOf(r.pts[i + 1] - r.pts[i]);
            }
        }
    }

    const float half = 260;
    Vec2 ctr = flat(p.position);
    Canvas c(1400, ctr.x - half, ctr.z - half, ctr.x + half, ctr.z + half, {12, 14, 22});
    world.drawMap(c, true);
    // Lumière de nuit : lampadaires en jaune pâle.
    for (float z = ctr.z - half; z < ctr.z + half; z += 4)
        for (float x = ctr.x - half; x < ctr.x + half; x += 4) {
            float l = world.lightLevel({x, 1, z});
            if (l > 0.3f && !world.insideBuilding({x, z}))
                c.rectPx(int(c.px(x)), int(c.py(z)), int(c.px(x + 4)) + 1, int(c.py(z + 4)) + 1, {255, 214, 120}, 0.16f);
        }
    // Caméra du joueur.
    Vec2 fwd = dirOf(p.heading);
    c.cone(ctr - fwd * 5.f, p.heading, 0.95f, 220, {120, 170, 255}, 0.10f);
    // Points d'apparition possibles : vert = caché de la caméra (on peut faire apparaître un PNJ),
    // rouge = visible (interdit).
    Rng rng(2026);
    int hidden = 0, seen = 0;
    for (int i = 0; i < 900; ++i) {
        Vec2 q(ctr.x + rng.range(-half, half), ctr.z + rng.range(-half, half));
        if (world.insideBuilding(q)) continue;
        bool vis = world.visibleToCamera(lift(q), 0.5f);
        c.disc(q, 2.0f, vis ? Color{240, 70, 70} : Color{80, 220, 120});
        (vis ? seen : hidden)++;
    }
    c.disc(ctr, 4.f, {255, 255, 255});
    c.arrow(ctr, fwd, 18, 3, {255, 255, 255});
    char buf[200];
    std::snprintf(buf, sizeof buf, "ETAPE 1 - SOCLE. JOUR %d  %02d:%02d  (NUIT)", clock.day(), int(clock.hour()), clock.minuteOfDay() % 60);
    c.rectPx(0, 0, c.width(), 74, {0, 0, 0}, 0.6f);
    c.text(14, 12, buf, 4, {255, 255, 255});
    std::snprintf(buf, sizeof buf, "BLANC: LUCA ET SA CAMERA. VERT: CACHE (%d)  ROUGE: VU PAR LA CAMERA (%d). JAUNE: LAMPADAIRES", hidden, seen);
    c.text(14, 44, buf, 2, {220, 220, 220});
    std::string path = out + "/etape-1.png";
    if (!c.savePng(path)) return 1;
    std::printf("image : %s (%d rayons)\n", path.c_str(), int(world.raycastCount()));
    return 0;
}

int main(int argc, char** argv) {
    std::string root = ".", out = "ai/out", step;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else step = argv[i];
    }
    if (step == "1") return demoStep1(root, out);
#ifdef MAI_DEMO_STEP2
    if (step == "2") return demoStep2(root, out);
#endif
    std::printf("usage : ai_demo <1..10> [--root depot] [--out dossier]\n");
    return 2;
}
