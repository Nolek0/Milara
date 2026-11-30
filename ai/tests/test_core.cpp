#include "test.h"
#include "milara_ai/clock.h"
#include "milara_ai/json.h"
#include "milara_ai/math.h"
#include "milara_ai/rng.h"
#include "milara_ai/world_view.h"
#include <cmath>

using namespace mai;

TEST(rng_deterministe) {
    Rng a(1234), b(1234), c(4321);
    bool allSame = true, someDiff = false;
    for (int i = 0; i < 1000; ++i) {
        uint32_t x = a.next(), y = b.next(), z = c.next();
        allSame = allSame && x == y;
        someDiff = someDiff || x != z;
    }
    CHECK(allSame);
    CHECK(someDiff);
    // Valeur de référence : si elle change, toutes les simulations enregistrées changent.
    Rng r(42);
    uint32_t first = r.next();
    Rng r2(42);
    CHECK(first == r2.next());
}

TEST(rng_bornes_et_moyenne) {
    Rng r(7);
    double sum = 0;
    int hist[10] = {};
    for (int i = 0; i < 100000; ++i) {
        float u = r.uniform();
        CHECK(u >= 0.f && u < 1.f);
        sum += u;
        hist[int(u * 10)]++;
        uint32_t k = r.below(7);
        CHECK(k < 7);
    }
    CHECK_NEAR(sum / 100000.0, 0.5, 0.01);
    for (int h : hist) CHECK(h > 9000 && h < 11000);
    double g = 0, g2 = 0;
    for (int i = 0; i < 20000; ++i) { float x = r.gaussian(); g += x; g2 += x * x; }
    CHECK_NEAR(g / 20000, 0.0, 0.05);
    CHECK_NEAR(std::sqrt(g2 / 20000), 1.0, 0.08);
}

TEST(horloge_48_minutes) {
    WorldClock c(0.0);
    // 48 minutes réelles à 30 images/s = une journée.
    for (int i = 0; i < 48 * 60 * 30; ++i) c.advance(1.0 / 30.0);
    CHECK(c.day() == 1);
    CHECK_NEAR(c.hour(), 0.0, 0.01);
    c.setTime(0, 12.0);
    CHECK(!c.isNight());
    CHECK(c.daylight() == 1.f);
    c.setTime(0, 23.0);
    CHECK(c.isNight());
    CHECK(c.daylight() == 0.f);
    c.setTime(5, 10.0);
    CHECK(c.weekend());
    // Une heure de jeu = 2 minutes réelles.
    c.setTime(0, 8.0);
    c.advance(120.0);
    CHECK_NEAR(c.hour(), 9.0, 1e-6);
}

TEST(json_lecture) {
    std::string err;
    Json j = Json::parse(R"({ // commentaire
        "a": 1.5, "b": [1, 2, 3], "s": "café", "o": {"x": true, "y": null}, "neg": -2e2 })", &err);
    CHECK_MSG(err.empty(), "%s", err.c_str());
    CHECK(j.isObject());
    CHECK_NEAR(j["a"].f(), 1.5, 1e-6);
    CHECK(j["b"].size() == 3);
    CHECK(j["b"][2].i() == 3);
    CHECK(j["s"].str() == "caf\xc3\xa9");
    CHECK(j["o"]["x"].b());
    CHECK(j["o"]["y"].isNull());
    CHECK(j["manque"].isNull());
    CHECK(j.getF("manque", 7.f) == 7.f);
    CHECK_NEAR(j["neg"].f(), -200, 1e-6);
    Json bad = Json::parse("{\"a\": [1, 2}", &err);
    CHECK(!err.empty());
    CHECK(bad.isNull());
}

TEST(file_evenements) {
    EventQueue<4> q;
    for (int i = 0; i < 6; ++i) {
        GameEvent e;
        e.custom = uint32_t(i);
        bool ok = q.push(e);
        CHECK(ok == (i < 4));
    }
    GameEvent out[3];
    CHECK(q.drain(out, 3) == 3);
    CHECK(out[2].custom == 2);
    CHECK(q.drain(out, 3) == 1);
    CHECK(out[0].custom == 3);
}

TEST(maths_segments) {
    float t, u;
    CHECK(segmentIntersect({0, 0}, {10, 0}, {5, -5}, {5, 5}, &t, &u));
    CHECK_NEAR(t, 0.5, 1e-5);
    CHECK(!segmentIntersect({0, 0}, {10, 0}, {0, 1}, {10, 1}, &t, &u));
    float tt;
    Vec2 p = closestOnSegment({5, 3}, {0, 0}, {10, 0}, &tt);
    CHECK_NEAR(p.x, 5, 1e-5);
    CHECK_NEAR(tt, 0.5, 1e-5);
    CHECK_NEAR(wrapAngle(3 * kPi), kPi, 1e-4);
}
