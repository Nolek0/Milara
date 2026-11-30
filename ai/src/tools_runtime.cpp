// Milara — outils à l'exécution : empreinte de l'état (rejeu), mémoire, explications.
#include "milara_ai/ai_world.h"
#include <cstdio>
#include <cstring>

namespace mai {

namespace {
struct Fnv {
    uint64_t h = 1469598103934665603ull;
    void bytes(const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    }
    template <class T> void v(const T& x) { bytes(&x, sizeof x); }
};
} // namespace

uint64_t AiWorld::stateHash() const {
    Fnv f;
    f.v(time_);
    for (const PedAgent& p : peds_) {
        if (!p.active) continue;
        f.v(p.id); f.v(p.pos.x); f.v(p.pos.z); f.v(p.vel.x); f.v(p.vel.z); f.v(p.heading);
        f.v(p.action); f.v(p.anim); f.v(p.mind.emo.fear); f.v(p.mind.emo.anger); f.v(p.mind.health);
        f.v(p.combat.act); f.v(p.route.step);
    }
    for (const CarAgent& c : cars_) {
        if (!c.active) continue;
        f.v(c.id); f.v(c.pos.x); f.v(c.pos.z); f.v(c.speed); f.v(c.heading); f.v(c.step); f.v(c.s);
    }
    f.v(wanted_.level); f.v(wanted_.heat); f.v(wanted_.lkp.x); f.v(wanted_.lkp.z);
    uint64_t r = rng_.state();
    f.v(r);
    return f.h;
}

size_t AiWorld::memoryBytes() const {
    return peds_.capacity() * sizeof(PedAgent) + cars_.capacity() * sizeof(CarAgent) + laneHead_.capacity() * sizeof(int) +
           touchedLanes_.capacity() * 4 + gridHead_.capacity() * 4 + gridNext_.capacity() * 4 + carGridHead_.capacity() * 4 +
           carGridNext_.capacity() * 4 + crossings_.capacity() * sizeof(ActiveCrossing) + nodeMaxWidth_.capacity() * 4 +
           linkClear_.capacity() * 4 + events_.capacity() * sizeof(TimedEvent) + outbox_.capacity() * sizeof(GameEvent) +
           reports_.capacity() * sizeof(PoliceReport) + squads_.capacity() * sizeof(Squad) + roadblocks_.capacity() * sizeof(Roadblock) +
           // Le calcul de chemin : tableaux par nœud et file de priorité.
           g_->nodes.size() * (4 + 4 + 4 + 1) + (g_->links.size() + g_->nodes.size()) * 8 + 256 * sizeof(Path);
}

std::string AiWorld::describeCar(int i) const {
    const CarAgent& c = cars_[size_t(i)];
    static const char* stops[] = {"rien", "feu", "priorite", "pieton", "carrefour", "file", "garee", "bloquee"};
    static const char* modes[] = {"normal", "poursuite", "fuite"};
    char buf[512];
    const PathStep& st = c.path.steps[c.step];
    std::snprintf(buf, sizeof buf,
                  "VOITURE %u (%s%s) : %.1f km/h, mode %s%s%s, troncon %u (%d/%d), arret : %s, attend depuis %.0f s\n"
                  "  conducteur : peur %.2f, colere %.2f ; style : vitesse x%.2f, ecart %.1f s, feux %s\n",
                  c.id, c.police ? "police" : "civile", c.parked ? ", garee" : "", c.speed * 3.6f, modes[int(c.mode)],
                  c.freeDrive ? ", conduite libre" : "", c.unstuckPhase ? ", se degage" : "", st.edge, c.step + 1, c.path.count,
                  stops[int(c.stopReason)], c.waitTime, c.driverFear, c.driverAnger, c.style.speedFactor, c.style.headway,
                  c.style.runsRedLights ? "grilles" : "respectes");
    return std::string(buf);
}

} // namespace mai
