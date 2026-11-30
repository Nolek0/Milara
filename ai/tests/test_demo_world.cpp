#include "test.h"
#include "city_map.h"
#include "demo_world.h"
#include <cmath>

using namespace mai;

static const CityMap& sharedMap() {
    static CityMap m;
    static bool loaded = false;
    if (!loaded) {
        std::string err;
        loaded = m.load(mai_test::repoRoot() + "/data/ville.json", &err);
        if (!loaded) std::printf("  carte introuvable : %s\n", err.c_str());
    }
    return m;
}

TEST(carte_chargee) {
    const CityMap& m = sharedMap();
    CHECK(m.roads.size() > 6000);
    CHECK(m.buildings.size() > 9000);
    CHECK(m.highways.size() == 7);
    // Repère du jeu : Z = -y.
    CHECK_NEAR(m.buildings[0].outline[0].z, 491.8, 0.01);
}

TEST(faux_jeu_rayons) {
    const CityMap& m = sharedMap();
    DemoWorld w(&m);
    // Un rayon qui traverse un immeuble de part en part est bloqué ; au-dessus du toit, il passe.
    int tested = 0;
    for (size_t bi = 0; bi < m.buildings.size() && tested < 50; bi += 97) {
        const auto& b = m.buildings[bi];
        Vec2 c(0, 0);
        for (Vec2 p : b.outline) c += p;
        c = c / float(b.outline.size());
        if (!pointInPolygon(c, b.outline)) continue; // forme creuse : on passe
        ++tested;
        CHECK(w.insideBuilding(c));
        Vec3 from(c.x - 80, 1.5f, c.z), to(c.x + 80, 1.5f, c.z);
        RayResult r = w.raycast(from, to);
        CHECK(r.blocked);
        CHECK(r.distance > 0 && r.distance < 160);
        RayResult high = w.raycast({from.x, 400, from.z}, {to.x, 400, to.z});
        CHECK(!high.blocked);
    }
    CHECK(tested >= 20);
}
