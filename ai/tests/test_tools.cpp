#include "test.h"
#include "sim_harness.h"
#include "milara_ai/json.h"
#include "milara_ai/replay.h"
#include <cmath>
#include <cstdio>

using namespace mai;

namespace {
// Un scénario complet et scripté : population, Luca qui marche, un coup de poing, un coup de feu.
// view : la vue à donner à l'IA (nullptr = le faux monde directement).
uint64_t scenario(SimHarness& h, uint64_t seed, WorldView* view, RecordingView* rec, float seconds) {
    h.init(mai_test::repoRoot(), {578, -446}, 600.f, seed);
    std::string err;
    AiConfig cfg = h.ai.config();
    loadPopulationSettings(Json::loadFile(mai_test::repoRoot() + "/assets/ai/population.json", &err), cfg.population);
    cfg.population.enabled = true;
    cfg.gangsEnabled = true;
    cfg.seed = seed;
    h.ai.init(h.graph, view ? view : h.world, cfg);
    h.clock.setTime(0, 17.0);
    PlayerState& pl = h.world->playerMut();
    Vec2 start = h.center;
    pl.position = lift(start);
    pl.outfitId = 2;
    const float dt = 1.f / 30.f;
    int frames = int(seconds * 30);
    for (int f = 0; f < frames; ++f) {
        // Luca marche en rond, lentement.
        float a = float(f) / 30.f * 0.05f;
        pl.position = lift(start + Vec2(std::cos(a), std::sin(a)) * 25.f);
        pl.heading = a + kPi * 0.5f;
        pl.velocity = dirOf(pl.heading) * 1.25f;
        if (f == 10 * 30 || f == 20 * 30) {
            // Le jeu signale un coup de poing puis un coup de feu de Luca.
            GameEvent e;
            e.type = f == 10 * 30 ? EventType::Punch : EventType::Gunshot;
            e.source = kPlayerId;
            e.position = pl.position;
            float best = 1e9f;
            for (const PedAgent& p : h.ai.peds())
                if (p.active && dist(p.pos, flat(pl.position)) < best) { best = dist(p.pos, flat(pl.position)); e.target = p.id; }
            if (e.type == EventType::Gunshot) e.target = kNoEntity;
            h.world->push(e);
        }
        h.clock.advance(dt);
        if (rec) rec->beginFrame(dt, h.clock.hour(), h.clock.day());
        h.ai.setTimeOfDay(h.clock.hour(), h.clock.day());
        h.ai.update(dt);
    }
    return h.ai.stateHash();
}
} // namespace

TEST(outil_determinisme) {
    SimHarness a, b, c;
    uint64_t ha = scenario(a, 4242, nullptr, nullptr, 40.f);
    uint64_t hb = scenario(b, 4242, nullptr, nullptr, 40.f);
    uint64_t hc = scenario(c, 4243, nullptr, nullptr, 40.f);
    std::printf("  empreintes : %016llx %016llx (autre graine %016llx)\n", (unsigned long long)ha, (unsigned long long)hb, (unsigned long long)hc);
    CHECK(ha == hb);
    CHECK(ha != hc);
    CHECK(a.ai.stats.punchesThrown + a.ai.stats.policeCalls + a.ai.stats.pedSpawns > 0);
}

TEST(outil_rejeu) {
    SimHarness a;
    std::string path = mai_test::outDir() + "/rejeu_test.mair";
    uint64_t hashA;
    size_t frames;
    {
        // On a besoin du faux monde avant de créer l'enregistreur : init en deux temps.
        a.init(mai_test::repoRoot(), {578, -446}, 600.f, 777);
        RecordingView rec(a.world, 777);
        hashA = scenario(a, 777, &rec, &rec, 30.f);
        rec.rec.note = "test de rejeu";
        CHECK(rec.rec.save(path));
        frames = rec.rec.frames.size();
    }
    Recording loaded;
    CHECK(loaded.load(path));
    CHECK(loaded.frames.size() == frames);
    CHECK(loaded.note == "test de rejeu");
    // Rejeu : nouveau monde, mêmes entrées.
    SimHarness b;
    b.init(mai_test::repoRoot(), {578, -446}, 600.f, loaded.seed);
    ReplayView rv(b.world, &loaded);
    std::string err;
    AiConfig cfg = b.ai.config();
    loadPopulationSettings(Json::loadFile(mai_test::repoRoot() + "/assets/ai/population.json", &err), cfg.population);
    cfg.population.enabled = true;
    cfg.gangsEnabled = true;
    cfg.seed = loaded.seed;
    b.ai.init(b.graph, &rv, cfg);
    while (rv.nextFrame()) {
        // La caméra du faux monde suit Luca tel qu'il a été enregistré.
        b.world->playerMut() = rv.frame().player;
        b.ai.setTimeOfDay(rv.frame().hour, rv.frame().day);
        b.ai.update(rv.frame().dt);
    }
    uint64_t hashB = b.ai.stateHash();
    std::printf("  %zu images rejouees ; empreinte %016llx / %016llx\n", frames, (unsigned long long)hashA, (unsigned long long)hashB);
    CHECK(hashA == hashB);
}

TEST(outil_test_de_charge) {
    SimHarness h;
    CHECK(h.init(mai_test::repoRoot(), {578, -446}, 300.f, 99, 256, 160));
    h.populate(256, 140);
    // Une fusillade au milieu de la foule pour charger perception, décisions et combat.
    h.ai.setRelation(Faction::Varrone, Faction::Player, -1.f);
    for (int k = 0; k < 6; ++k) {
        float along;
        uint32_t e = h.graph->nearestEdge(h.center + dirOf(float(k)) * 20.f, 30.f, EdgePeds, &along);
        int g = h.ai.spawnCombatant(h.graph->pointAt(e, along), Faction::Varrone, CombatRole::Gangster, WeaponClass::Pistol);
        if (g >= 0) h.ai.pedsMut()[size_t(g)].mind.playerAwareness = 1.f;
    }
    h.world->playerMut().position = lift(h.center);
    h.world->playerMut().weaponDrawn = true;
    double worst = 0;
    for (int f = 0; f < 60 * 30; ++f) {
        h.step(1.f / 30.f);
        if (f > 30) worst = std::max(worst, h.ai.profiler().stat(AiSystem::Total).msFrame);
    }
    const Profiler& p = h.ai.profiler();
    size_t mem = h.ai.memoryBytes() + h.graph->memoryBytes();
    std::printf("  %d pietons, %d voitures : %.3f ms en moyenne, %.3f ms au pire (Mac) ; memoire %.1f Mo\n", h.ai.activeCount(),
                h.ai.activeCarCount(), p.avgMs(AiSystem::Total), worst, double(mem) / (1024.0 * 1024.0));
    for (int s = 0; s < int(AiSystem::Total); ++s)
        if (p.avgMs(AiSystem(s)) > 0.0005) std::printf("    %-11s %.4f ms\n", systemName(AiSystem(s)), p.avgMs(AiSystem(s)));
    // Budget Switch : 1,5 ms en moyenne et 3 ms au pire, avec un Cortex-A57 ~10 fois plus lent que le Mac.
    CHECK(p.avgMs(AiSystem::Total) * 10.0 < 1.5);
    CHECK(worst * 10.0 < 3.0 * 2.0); // le pire cas inclut des pics système du Mac : marge x2
    CHECK(mem < 24u * 1024 * 1024);
}

TEST(outil_explication) {
    SimHarness h;
    CHECK(h.init(mai_test::repoRoot(), {578, -446}, 200.f, 3));
    h.populate(10, 5);
    int g = h.ai.spawnCombatant(h.center, Faction::Police, CombatRole::Cop, WeaponClass::Pistol);
    for (int f = 0; f < 60; ++f) h.step(1.f / 30.f);
    std::string e1 = h.ai.explainPed(g);
    std::string e2 = h.ai.explainPed(0);
    int car = -1;
    for (int i = 0; i < int(h.ai.cars().size()); ++i) if (h.ai.cars()[size_t(i)].active) { car = i; break; }
    std::string e3 = car >= 0 ? h.ai.describeCar(car) : std::string();
    CHECK(e1.find("combat :") != std::string::npos);
    CHECK(e2.find("notes :") != std::string::npos);
    CHECK(e3.find("VOITURE") != std::string::npos);
    std::printf("%s%s", e1.c_str(), e3.c_str());
}
